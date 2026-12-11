from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Optional

@dataclass
class Upload:
    """Etat d'un upload en cours ou termine.

    Un upload est identifie par `upload_id` (fourni par l'implant). Il est
    compose de `chunk_total` chunks, indexes de 0 a chunk_total - 1.
    """
    upload_id: str
    client_id: str
    file_name: str
    chunk_total: int
    upload_dir: Path
    chunks_received: int = 0
    sha256_expected: Optional[str] = None
    sha256_actual: Optional[str] = None
    created_at: datetime = field(default_factory=datetime.now)
    completed_at: Optional[datetime] = None
    is_complete: bool = False
    is_valid: bool = False

    def chunk_path(self, chunk_index: int) -> Path:
        """Chemin du fichier de chunk, zero-padded sur 8 chiffres."""
        return self.upload_dir / "chunks" / f"{chunk_index:08d}.chunk"

    def final_path(self) -> Path:
        """Chemin du fichier reconstitue."""
        return self.upload_dir / self.file_name