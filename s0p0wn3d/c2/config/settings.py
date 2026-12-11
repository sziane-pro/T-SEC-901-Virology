from pathlib import Path

# Racine du projet (le dossier qui contient controller/, config/, etc.)
PROJECT_ROOT = Path(__file__).resolve().parent.parent

# Repertoire de stockage des uploads. Cree au premier upload si absent.
UPLOAD_DIR = PROJECT_ROOT / "uploads"

# Taille maximale acceptee par requete (Flask). 512 Ko brut -> ~683 Ko en
# Base64 + overhead JSON -> ~684 Ko. On laisse 2 Mo de marge pour absorber
# les variations et les en-tetes.
MAX_CONTENT_LENGTH = 2 * 1024 * 1024  # 2 Mo

# Taille maximale d'un fichier uploade (garde-fou contre les abus).
# 1 Go est suffisant pour un dump LSASS ou une ruche SAM.
MAX_UPLOAD_SIZE = 1024 * 1024 * 1024  # 1 Go