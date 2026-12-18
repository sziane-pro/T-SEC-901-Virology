import os
import threading
import logging
from logging.handlers import RotatingFileHandler
import flask.cli
from controller.clients import ClientManager
from controller.commands import CommandManager
from controller.uploads import UploadManager
from controller.network import app, setup_network
from controller.cli import C2Console

# Chemins ancres sur ce fichier : le serveur doit demarrer depuis n'importe
# quel repertoire. Les .pem ne sont pas versionnes (c2/config est ignore).
BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CERT_PATH = os.path.join(BASE_DIR, "config", "cert.pem")
KEY_PATH = os.path.join(BASE_DIR, "config", "key.pem")

def setup_server_logs():
    """Configure les logs de Flask pour qu'ils aillent dans un fichier."""
    log_dir = "logs"
    if not os.path.exists(log_dir):
        os.makedirs(log_dir)

    # Permet de définir le format du log (Date - Niveau - Message)
    formatter = logging.Formatter('%(asctime)s - %(levelname)s - %(message)s')

    file_handler = RotatingFileHandler(
        os.path.join(log_dir, "c2_server.log"), 
        maxBytes=5*1024*1024, 
        backupCount=3
    )
    file_handler.setFormatter(formatter)

    werkzeug_logger = logging.getLogger('werkzeug')
    werkzeug_logger.setLevel(logging.INFO)
    
    werkzeug_logger.handlers = [] 
    
    werkzeug_logger.addHandler(file_handler)
    
    werkzeug_logger.propagate = False 

def tls_context():
    """Renvoie (cert, key) si les deux fichiers existent, sinon None.

    Sans ce repli, un clone sans certificat ne demarre plus du tout : le
    serveur doit rester lancable en HTTP clair pour le developpement.
    """
    if os.path.isfile(CERT_PATH) and os.path.isfile(KEY_PATH):
        return (CERT_PATH, KEY_PATH)

    print("[!] Certificat absent dans c2/config : demarrage en HTTP clair")
    return None

def main():
    setup_server_logs()

    flask.cli.show_server_banner = lambda *args, **kwargs: None

    client_manager = ClientManager()
    commands_manager = CommandManager(client_manager)
    uploads_manager = UploadManager()

    setup_network(client_manager, commands_manager, uploads_manager)

    ssl_ctx = tls_context()

    server_thread = threading.Thread(
        target=lambda: app.run(
            host="0.0.0.0",
            port=8080,
            threaded=True,
            ssl_context=ssl_ctx,
            debug=False
        )
    )

    server_thread.daemon = True
    server_thread.start()

    scheme = "https" if ssl_ctx else "http"
    print(f"[*] Serveur C2 demarre sur {scheme}://0.0.0.0:8080")

    try:
        console = C2Console(client_manager, commands_manager)
        console.cmdloop()
    except KeyboardInterrupt:
        print("\n[*] Arret du C2.")

if __name__ == "__main__":
    main()
