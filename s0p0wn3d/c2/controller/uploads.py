import base64
import hashlib
import json
import re
import shutil
import threading
from datetime import datetime
from pathlib import Path

from config.settings import MAX_UPLOAD_SIZE, UPLOAD_DIR
from controller.models.upload import Upload
from controller.cred_store import CredStore, detect_cred_mode

_VALID_UPLOAD_ID = re.compile(r"^[A-Za-z0-9_-]{1,64}$")


class UploadManager:
    """Gere les uploads chunkes des implants.

    Stockage sur disque :
        uploads/<upload_id>/
            meta.json          # metadonnees (file_name, chunk_total, sha256, ...)
            chunks/
                00000000.chunk
                00000001.chunk
                ...
            <file_name>        # fichier reconstitue (apres le dernier chunk)

    Idempotence : un chunk deja recu (meme upload_id, meme chunk_index) est
    ignore. C'est necessaire car un retry reseau apres un 200 perdu ne doit
    pas dupliquer les donnees.
    """
    
    def __init__(self, upload_dir: Path = None, cred_store: CredStore = None):
        self.upload_dir = upload_dir or UPLOAD_DIR
        self.uploads: dict[str, Upload] = {}
        self._lock = threading.Lock()
        self.cred_store = cred_store or CredStore(self.upload_dir)

    # --- API publique ------------------------------------------------------

    def receive_chunk(self, upload_id: str, client_id: str, file_name: str,
                      chunk_index: int, chunk_total: int, data_b64: str,
                      sha256: str = None) -> tuple[bool, str, int, int]:
        """Recoit un chunk. Retourne (ok, message, received, total).

        - ok : True si le chunk a ete accepte (ou deja present).
        - message : 'OK', 'sha256 mismatch', etc.
        - received : nombre de chunks recus apres cet appel.
        - total : chunk_total attendu.
        """
        if not upload_id or not _VALID_UPLOAD_ID.match(upload_id):
            return False, "invalid upload_id", 0, chunk_total
        if chunk_total <= 0:
            return False, "chunk_total must be > 0", 0, chunk_total
        if chunk_index < 0 or chunk_index >= chunk_total:
            return False, f"chunk_index {chunk_index} out of range", 0, chunk_total
        if not file_name or "/" in file_name or "\\" in file_name or ".." in file_name:
            return False, "invalid file_name", 0, chunk_total

        with self._lock:
            upload = self._get_or_create_upload(upload_id, client_id, file_name, chunk_total)
            if upload is None:
                return False, "upload_id conflict", 0, chunk_total

            chunk_path = upload.chunk_path(chunk_index)

            # Idempotence : si le chunk existe deja, on ne le reecrit pas.
            if not chunk_path.exists():
                try:
                    raw = base64.b64decode(data_b64, validate=True)
                except Exception as e:
                    return False, f"invalid base64: {e}", upload.chunks_received, chunk_total

                current_size = sum(
                    p.stat().st_size for p in (upload.upload_dir / "chunks").glob("*.chunk")
                ) if (upload.upload_dir / "chunks").exists() else 0
                if current_size + len(raw) > MAX_UPLOAD_SIZE:
                    return False, "upload exceeds MAX_UPLOAD_SIZE", upload.chunks_received, chunk_total

                chunk_path.parent.mkdir(parents=True, exist_ok=True)
                chunk_path.write_bytes(raw)
                upload.chunks_received += 1

            # Si c'est le dernier chunk, on tente le reassemblage.
            if chunk_index == chunk_total - 1:
                ok, message = self._finalize(upload, sha256)
                if not ok:
                    return False, message, upload.chunks_received, chunk_total
                return True, "OK", upload.chunks_received, chunk_total

            # Si tous les chunks sont la mais qu'on n'a pas encore reassemble,
            # c'est que le dernier chunk n'a pas encore ete recu. On attend.
            return True, "OK", upload.chunks_received, chunk_total

    def get_upload(self, upload_id: str) -> Upload | None:
        with self._lock:
            return self.uploads.get(upload_id)

    def list_uploads(self, client_id: str = None) -> list[Upload]:
        with self._lock:
            if client_id is None:
                return list(self.uploads.values())
            return [u for u in self.uploads.values() if u.client_id == client_id]

    # --- Interne -----------------------------------------------------------

    def _get_or_create_upload(self, upload_id: str, client_id: str,
                              file_name: str, chunk_total: int) -> Upload | None:
        if upload_id in self.uploads:
            existing = self.uploads[upload_id]
            # Verification de coherence : meme client, meme fichier, meme total.
            if (existing.client_id != client_id or
                    existing.file_name != file_name or
                    existing.chunk_total != chunk_total):
                return None
            return existing

        upload_path = self.upload_dir / upload_id
        upload_path.mkdir(parents=True, exist_ok=True)

        upload = Upload(
            upload_id=upload_id,
            client_id=client_id,
            file_name=file_name,
            chunk_total=chunk_total,
            upload_dir=upload_path,
        )
        self.uploads[upload_id] = upload
        self._write_meta(upload)
        return upload

    def _finalize(self, upload: Upload, sha256_expected: str | None) -> tuple[bool, str]:
        """Concatene les chunks, verifie le hash, ecrit le fichier final."""
        # Verifier que tous les chunks sont presents.
        missing = [
            i for i in range(upload.chunk_total)
            if not upload.chunk_path(i).exists()
        ]
        if missing:
            return False, f"missing chunks: {missing[:5]}..."

        # Concatener.
        final_path = upload.final_path()
        hasher = hashlib.sha256()
        with open(final_path, "wb") as out:
            for i in range(upload.chunk_total):
                chunk_data = upload.chunk_path(i).read_bytes()
                out.write(chunk_data)
                hasher.update(chunk_data)

        upload.sha256_actual = hasher.hexdigest()
        upload.sha256_expected = sha256_expected

        # Verifier le hash si fourni.
        if sha256_expected is not None:
            if upload.sha256_actual.lower() != sha256_expected.lower():
                # Hash invalide : on garde les chunks, on supprime le fichier final.
                final_path.unlink(missing_ok=True)
                upload.is_complete = False
                upload.is_valid = False
                self._write_meta(upload)
                return False, "sha256 mismatch"

        upload.is_complete = True
        upload.is_valid = True
        upload.completed_at = datetime.now()
        self._write_meta(upload)

        # Nettoyage : on supprime le repertoire chunks/ (le fichier final reste).
        shutil.rmtree(upload.upload_dir / "chunks", ignore_errors=True)

        # Detection automatique d'un dump de credentials (convention de nommage).
        # Le mode est deduit du nom de fichier : cred_<mode>_<session>_<ts>.dmp
        detected = detect_cred_mode(upload.file_name)
        if detected is not None:
            mode, kind = detected
            self.cred_store.record(
                upload_id=upload.upload_id,
                client_id=upload.client_id,
                mode=mode,
                kind=kind,
                file_name=upload.file_name,
                size=final_path.stat().st_size,
                sha256=upload.sha256_actual or "",
            )

        return True, "OK"

    def _write_meta(self, upload: Upload) -> None:
        meta = {
            "upload_id": upload.upload_id,
            "client_id": upload.client_id,
            "file_name": upload.file_name,
            "chunk_total": upload.chunk_total,
            "chunks_received": upload.chunks_received,
            "sha256_expected": upload.sha256_expected,
            "sha256_actual": upload.sha256_actual,
            "created_at": upload.created_at.isoformat(),
            "completed_at": upload.completed_at.isoformat() if upload.completed_at else None,
            "is_complete": upload.is_complete,
            "is_valid": upload.is_valid,
        }
        meta_path = upload.upload_dir / "meta.json"
        meta_path.write_text(json.dumps(meta, indent=2))