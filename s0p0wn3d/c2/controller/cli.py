import cmd
import time
import sys
from controller.network import network_check
import questionary
from datetime import datetime

class C2Console(cmd.Cmd):
    prompt = 'sOPown3d > '
    intro = """
        ___________                     _____     _ 
        |  _  | ___ \                  |____ |   | |
     ___| | | | |_/ /____      ___ __      / / __| |
    / __| | | |  __/ _ \ \ /\ / / '_ \     \ \/ _` |
    \__ \ \_/ / | | (_) \ V  V /| | | |.___/ / (_| |
    |___/\___/\_|  \___/ \_/\_/ |_| |_|\____/ \__,_|
                                                                                          
    [ C2 Controller v1.0 - Ready ]
    Tapez 'help' ou '?' pour voir les commandes.
    """

    def __init__(self, manager, command_manager):
        super().__init__()
        self.manager = manager
        self.command_manager = command_manager
        self.current_target = None

    # COMMANDE 1 : Lister les agents
    def do_list(self, arg):
        """Affiche la liste des agents connectés. Usage: list"""
        clients = self.manager.get_clients_summary()
        if not clients:
            print("Aucun agent disponible")
            return
        for c in clients:
            statut_icone = "🟢 En ligne" if c["is_active"] else "🔴 Hors ligne"
            print(f"[{c['client_id'][:8]}] | {statut_icone} | Dernière vue: {c['last_seen']}")

    # COMMANDE 2 : Générer un agent
    def do_generate(self, arg):
        """Génère un nouvel agent. Usage: generate <nom> <shared_key> OU juste 'generate' pour interactif."""
        args = arg.split()
        
        # Si l'utilisateur tape juste "generate", on utilise questionary
        if len(args) < 2:
            client = questionary.text("Nom de l'agent : ").ask()
            key = questionary.text("Définissez votre shared_key : ").ask()
            if not client or not key:
                return
        else:
            # Si l'utilisateur tape "generate agent1 dummy_key"
            client, key = args[0], args[1]

        self.manager.create_client(client, key)
        print(f"[+] Agent `{client}` créé avec succès")
        print(f"[+] Clé `{key}` créée avec succès")

    # COMMANDE 3 : Sélectionner un agent
    def do_use(self, arg):
        """Sélectionne un agent cible. Usage: use [client_id]"""
        
        # CAS 1 : L'utilisateur a tapé "use" tout court -> On affiche le menu interactif
        if not arg:
            clients = self.manager.get_clients_summary()
            if not clients:
                print("[-] Aucun agent disponible.")
                return
            
            agent_choices = [
                questionary.Choice(
                    title=f"{c['client_id']} | {'🟢 En ligne' if c['is_active'] else '🔴 Hors ligne'}",
                    value=c['client_id']
                )
                for c in clients
            ]
            
            target_client_id = questionary.select(
                "Sélectionnez l'agent cible :",
                choices=agent_choices
            ).ask()
            
            if target_client_id is None:
                return
                
            self.current_target = target_client_id

        # CAS 2 :
        else:
            clients = self.manager.get_clients_summary()
            target = next((c for c in clients if c['client_id'].startswith(arg)), None)
            
            if target:
                self.current_target = target['client_id']
            else:
                print(f"[-] Agent introuvable avec l'ID : {arg}")
                return

        # Mise à jour du prompt
        self.prompt = f"sOPown3d({self.current_target[:8]}) > "
        print(f"[+] Agent sélectionné : {self.current_target}")
        print("[*] Tapez 'back' pour revenir au menu principal.")

    # COMMANDE 4 : Envoyer une commande (Utilise la cible sélectionnée)
    def do_send(self, arg):
        """Envoie une commande à l'agent sélectionné. Usage: send <commande>"""
        if not self.current_target:
            print("[-] Veuillez d'abord sélectionner un agent avec 'use <id>'.")
            return
            
        if not arg:
            commands = self.command_manager.get_commands_summary()
            if not commands:
                print("[-] Aucune commande disponible")
                return
                
            command_choices = [
                questionary.Choice(
                    title=f"{c['action_type']}",
                    value=c['action_type']
                )
                for c in commands
            ]

            target_command_name = questionary.select(
                "Sélectionnez une commande :",
                choices=command_choices
            ).ask()

            if not target_command_name:
                return None
            
        command_id = self.command_manager.generate_command_id()
        self.command_manager.queue_command(self.current_target, command_id, arg)
        print(f"[+] Commande '{arg}' mise en file d'attente pour l'agent {self.current_target[:8]}.")
        print("[*] Elle sera envoyée au prochain beacon.")

        # print(f"[*] Commande '{arg}' envoyée. En attente du résultat...")

        # timeout = 30
        # start_time = time.time()
        # result = None

        # try:
        #     while time.time() - start_time < timeout:
        #         result = self.command_manager.get_command_result(self.current_target, command_id)
        #         if result:
        #             break
                
        #         sys.stdout.write(".")
        #         sys.stdout.flush()
        #         time.sleep(1)
        # except KeyboardInterrupt:
        #     print("\n[-] Attente annulée par l'utilisateur.")
        #     return
        
        # print()

        # if result:
        #     print(f"\n[+] Résultat de la commande :")
        #     print("-" * 40)
        #     print(result)
        #     print("-" * 40)
        # else:
        #     print(f"[-] Timeout : L'agent n'a pas répondu dans les {timeout} secondes.")
        #     print("[*] La commande reste dans sa file d'attente.")

    # COMMANDE 5 : Vérification réseau
    def do_netcheck(self, arg):
        """Vérifie la connectivité réseau. Usage: netcheck <url> [timeout]"""
        if not arg:
            url = questionary.text("url :", default="https://google.com").ask()
            timeout = questionary.text("timeout :", default="10").ask()
        else:
            args = arg.split()
            url = args[0]
            timeout = args[1] if len(args) > 1 else "10"

        if not url:
            return

        print(f"[*] Test de {url} avec un timeout de {timeout}s...")
        status = network_check(url, timeout=int(timeout))
        
        if status is True:
            print("[+] Network is up and running.")
        elif status is False:
            print("[-] Network is down.")
        else:
            print(f"[-] {status}")

    # COMMANDE 6 : Back
    def do_back(self, arg):
        """Quitte la session de l'agent en cours et revient au menu principal. Usage: back"""
        
        if not self.current_target:
            print("[-] Vous n'êtes pas dans une session d'agent.")
            return

        print(f"[*] Fermeture de la session avec l'agent {self.current_target[:8]}...")
        
        self.current_target = None
        self.prompt = 'sOPown3d > '

    # COMMANDE 7: Queued
    def do_queued(self, arg):
        """Affiche les commandes en attente. Usage: queued [client_id]"""
        target = arg.strip() or None
        commands = self.command_manager.get_queued_commands_summary(target)

        if not commands:
            print("[-] Aucune commande en attente.")
            return

        print(f"{'CLIENT':<12} | {'CMD_ID':<10} | {'ACTION':<20} | {'CREATED':<20} | {'STATE'}")
        print("-" * 90)
        for c in commands:
            state = "ANNULÉE" if c["cancelled"] else "EN ATTENTE"
            print(
                f"{c['client_id'][:12]:<12} | "
                f"{c['command_id'][:8]:<10} | "
                f"{c['action_type']:<20} | "
                f"{c['created_at']:<20} | "
                f"{state}"
            )

    # COMMANDE 8: Cancel
    def do_cancel(self, arg):
        """Annuler l'envoie d'une commande. Usage: cancel <client_id> <command_id> OU juste 'cancel' pour interactif."""
        
        args = arg.split()

        if len(args) == 1:
            print("[-] cancel requiert 2 arguments. Pour le mode interactif, aucun argument est necessaire.")
            return
        
        if not args:
            clients = self.manager.get_clients_summary()

            if not clients:
                print("[-] Aucun agent disponible.")
                return

            agent_choices = [
                questionary.Choice(
                    title=f"{c['client_id']} | {'🟢 En ligne' if c['is_active'] else '🔴 Hors ligne'}",
                    value=c['client_id']
                )
                for c in clients
            ]

            target_client_id = questionary.select(
                "Sélectionnez l'agent cible :",
                choices=agent_choices
            ).ask()
            
            if target_client_id is None:
                return

            commands = self.command_manager.get_queued_commands_summary(target_client_id)

            if not commands:
                print("[-] Aucune commande en attente.")
                return
            
            command_id_choice = [
                questionary.Choice(
                    title=f"{c['command_id']} | {c['action_type']} | {'ANNULÉE ' if c['cancelled'] else 'EN ATTENTE'}",
                    value=c['command_id']
                )
                for c in commands
            ]
            
            target_command_id = questionary.select(
                "Sélectionnez l'id de commande :",
                choices=command_id_choice
            ).ask()
            
            if target_command_id is None:
                return

            self.command_manager.cancel_queue_command(target_command_id, target_client_id)
            print(f"[+] Commande {target_command_id} supprimé de la liste.")
        else:
            clientId, commandId = args[0], args[1]
            self.command_manager.cancel_queue_command(commandId, clientId)
            print(f"[+] Commande {commandId} supprimé de la liste.")

    # COMMANDE 9 : Quitter
    def do_exit(self, arg):
        """Quitte le programme."""
        print("Exiting the program.")
        return True

    # Alias pour dire "quit"
    def do_quit(self, arg):
        """Quitte le programme. Usage: quit"""
        return self.do_exit(arg)

    # Gère Ctrl+C
    def do_EOF(self, arg):
        print()
        return self.do_exit(arg)
