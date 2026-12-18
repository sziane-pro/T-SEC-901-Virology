"""Stockage des metadonnees de dumps de credentials.

Un dump est identifie par son `upload_id` (cote implant). Le `CredStore`
enrichit l'`Upload` existant avec des metadonnees specifiques :
    - mode : 'classic' | 'stealth' | 'list'
    - kind : 'lsass' | 'sam' | 'credman'

Le stockage lourd (le .dmp) reste dans `uploads/<upload_id>/<file_name>`,
gere par `UploadManager`. Ici on ne stocke que le mapping upload_id -> mode,
pour que la console puisse filtrer et parser correctement.
"""
import json
import threading
from dataclasses import dataclass, asdict
from datetime import datetime
from pathlib import Path
from typing import Optional

from config.settings import UPLOAD_DIR


@dataclass
class CredRecord:
    upload_id: str
    client_id: str
    mode: str            # 'classic' | 'stealth' | 'list'
    kind: str            # 'lsass' | 'sam' | 'credman'
    file_name: str
    size: int
    sha256: str
    recorded_at: datetime
    parsed: bool = False
    parsed_at: Optional[datetime] = None
    parse_output: Optional[str] = None   # chemin vers le .txt parse (si dispo)

    def to_dict(self) -> dict:
        d = asdict(self)
        d["recorded_at"] = self.recorded_at.isoformat()
        d["parsed_at"] = self.parsed_at.isoformat() if self.parsed_at else None
        return d


class CredStore:
    """Index des dumps de credentials, indexe par upload_id.

    Persistance : un fichier `uploads/<upload_id>/cred.json` par dump.
    Le `UploadManager` gere le cycle de vie du dump (chunks, sha256) ;
    le `CredStore` ne fait que tracer le mode et le resultat du parsing.
    """

    def __init__(self, upload_dir: Path = None):
        self.upload_dir = upload_dir or UPLOAD_DIR
        self._lock = threading.Lock()
        self._records: dict[str, CredRecord] = {}
        self._load_existing()

    # --- API publique ------------------------------------------------------

    def record(self, upload_id: str, client_id: str, mode: str,
               kind: str, file_name: str, size: int, sha256: str) -> CredRecord:
        """Enregistre un dump. Idempotent : si deja present, retourne l'existant."""
        with self._lock:
            if upload_id in self._records:
                return self._records[upload_id]

            rec = CredRecord(
                upload_id=upload_id,
                client_id=client_id,
                mode=mode,
                kind=kind,
                file_name=file_name,
                size=size,
                sha256=sha256,
                recorded_at=datetime.now(),
            )
            self._records[upload_id] = rec
            self._write(rec)
            return rec

    def get(self, upload_id: str) -> Optional[CredRecord]:
        with self._lock:
            return self._records.get(upload_id)

    def list_by_client(self, client_id: str = None) -> list[CredRecord]:
        with self._lock:
            if client_id is None:
                return sorted(self._records.values(),
                              key=lambda r: r.recorded_at, reverse=True)
            return sorted(
                [r for r in self._records.values() if r.client_id == client_id],
                key=lambda r: r.recorded_at, reverse=True)

    def mark_parsed(self, upload_id: str, output_path: str) -> None:
        with self._lock:
            rec = self._records.get(upload_id)
            if not rec:
                return
            rec.parsed = True
            rec.parsed_at = datetime.now()
            rec.parse_output = output_path
            self._write(rec)

    # --- interne -----------------------------------------------------------

    def _write(self, rec: CredRecord) -> None:
        path = self.upload_dir / rec.upload_id / "cred.json"
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps(rec.to_dict(), indent=2))

    def _load_existing(self) -> None:
        """Recharge les cred.json deja sur disque au demarrage du C2."""
        if not self.upload_dir.exists():
            return
        for cred_file in self.upload_dir.glob("*/cred.json"):
            try:
                data = json.loads(cred_file.read_text())
                rec = CredRecord(
                    upload_id=data["upload_id"],
                    client_id=data["client_id"],
                    mode=data["mode"],
                    kind=data["kind"],
                    file_name=data["file_name"],
                    size=data["size"],
                    sha256=data["sha256"],
                    recorded_at=datetime.fromisoformat(data["recorded_at"]),
                    parsed=data.get("parsed", False),
                    parsed_at=(datetime.fromisoformat(data["parsed_at"])
                               if data.get("parsed_at") else None),
                    parse_output=data.get("parse_output"),
                )
                self._records[rec.upload_id] = rec
            except (KeyError, ValueError, json.JSONDecodeError):
                # Fichier corrompu : on ignore plutot que de crasher le C2.
                continue


def detect_cred_mode(file_name: str) -> Optional[tuple[str, str]]:
    """Detecte si un upload est un dump de credentials a partir du nom.

    Conventions supportees :
        - cred_<mode>_<session>_<timestamp>.dmp
        - ~wd_<...>  (mode classic)
        - ~sam_<...> (mode stealth)
    Retourne (mode, kind) ou None si ce n'est pas un dump de credentials.
    """
    if not file_name:
        return None
    if file_name.startswith("~wd_"):
        return ("classic", "lsass")
    if file_name.startswith("~sam_"):
        return ("stealth", "sam")
    if not file_name.startswith("cred_"):
        return None
    parts = file_name.split("_")
    if len(parts) < 2:
        return None
    mode = parts[1]
    if mode == "classic":
        return ("classic", "lsass")
    if mode == "stealth":
        return ("stealth", "sam")
    if mode == "list":
        return ("list", "credman")
    return None