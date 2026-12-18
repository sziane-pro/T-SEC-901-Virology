import os
import threading
import logging
import flask.cli
from controller.clients import ClientManager
from controller.commands import CommandManager
from controller.uploads import UploadManager
from controller.network import app, setup_network
from controller.cli import C2Console
from controller.cred_store import CredStore

# Chemins ancres sur ce fichier : le serveur doit demarrer depuis n'importe
# quel repertoire. Les .pem ne sont pas versionnes (c2/config est ignore).
BASE_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CERT_PATH = os.path.join(BASE_DIR, "config", "cert.pem")
KEY_PATH = os.path.join(BASE_DIR, "config", "key.pem")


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
    flask.cli.show_server_banner = lambda *args, **kwargs: None

    # Niveau INFO : c'est ici que remontent les erreurs de poignee de main TLS.
    # "Bad request version" signale un client HTTPS sur un serveur HTTP.
    logging.getLogger("werkzeug").setLevel(logging.INFO)

    client_manager = ClientManager()
    commands_manager = CommandManager(client_manager)
    cred_store = CredStore()
    uploads_manager = UploadManager(cred_store=cred_store)

    setup_network(client_manager, commands_manager, uploads_manager, cred_store)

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
        console = C2Console(client_manager, commands_manager, cred_store)
        console.cmdloop()
    except KeyboardInterrupt:
        print("\n[*] Arret du C2.")

if __name__ == "__main__":
    main()
