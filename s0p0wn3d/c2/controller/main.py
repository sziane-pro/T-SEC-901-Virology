import threading
import logging
import flask.cli
from controller.clients import ClientManager
from controller.commands import CommandManager
from controller.network import app, setup_network
from controller.cli import C2Console

def main():
    flask.cli.show_server_banner = lambda *args, **kwargs: None
    
    log = logging.getLogger('werkzeug')
    log.setLevel(logging.ERROR) 

    client_manager = ClientManager()
    commands_manager = CommandManager(client_manager)

    setup_network(client_manager, commands_manager)

    server_thread = threading.Thread(
        target=lambda: app.run(
            host="0.0.0.0",
            port=8080,
            threaded=True,  
            ssl_context=("config/cert.pem", "config/key.pem"),
            debug=False
        )
    )

    server_thread.daemon = True
    server_thread.start()
    #print("[*] Serveur C2 démarré sur https://0.0.0.0:8080")

    try:
        console = C2Console(client_manager, commands_manager)
        console.cmdloop()
    except KeyboardInterrupt:
        print("\n[*] Arrêt du C2.")

if __name__ == "__main__":
    main()
