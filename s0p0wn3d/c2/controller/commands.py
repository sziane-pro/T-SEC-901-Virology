from controller.models.command_result import CommandResult
from controller.models.command import Command
from datetime import datetime
import queue
import uuid
import time

class CommandManager:
    def __init__(self, client_manager):
        self.client_manager = client_manager  # référence vers le ClientManager
        self.commands = {}                    # command_id -> Command (fiche complète)
        self.command_results = {}             # client_id -> {command_id: CommandResult}
        self.command_queues = {}              # client_id -> queue.Queue[Command]

    def generate_command_id(self):
        return str(uuid.uuid4())

    def queue_command(self, client_id, command_id, command):
        """Crée la commande et la met en file pour l'agent cible.

        Une seule opération : la fiche et la file ne peuvent pas diverger.
        """

        if not client_id or not command_id or not command:
            return "One or more required arguments are missing."

        cmd = Command(
            command_id=command_id,
            client_id=client_id,
            action_type=command,
            created_at=datetime.now(),
        )

        self.commands[command_id] = cmd
        self.command_queues.setdefault(client_id, queue.Queue()).put(cmd)
        return cmd

    def cancel_queue_command(self, command_id, client_id):
        if not command_id or not client_id:
            return None
        
        command = self.commands.get(command_id)
        if not command:
            return None

        if command.client_id != client_id:
            return None

        if command.send_at is not None:
            return None

        command.cancelled = True
        self.commands.pop(command_id, None)
        return True

    def verify_command_id(self, command_id, client_id):
        if not command_id or not client_id:
            return None
        
        commande_cible = self.commands.get(command_id)

        if not commande_cible:
            return None

        if commande_cible.client_id != client_id:
            return None

        return True

    def wait_for_command(self, client_id, timeout):

        if not client_id:
            return None

        channel = self.command_queues.setdefault(client_id, queue.Queue())
        deadline = time.monotonic() + timeout

        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return None

            try:
                cmd = channel.get(timeout=remaining)
            except queue.Empty:
                return None
            
            if getattr(cmd, "cancelled", False):
                continue
            
            if cmd.send_at is not None:
                continue
            
            cmd.send_at = datetime.now()
            return cmd

    def save_command_result(self, client_id, command_id, result, status):

        if not client_id or not command_id or not result or not status:
            return None

        if client_id not in self.command_results:
            self.command_results[client_id] = {}

        result_model = CommandResult(
            client_id=client_id,
            command_id=command_id,
            result=result,
            status=status,
        )

        self.command_results[client_id][command_id] = result_model

        self.client_manager.update_last_seen(client_id)
        self.client_manager.update_last_result(client_id, result)

        return result_model

    def get_command_result(self, client_id, command_id):
        return self.command_results.get(client_id, {}).get(command_id, None)

    def get_all_command_results_for_client(self, client_id):
        return self.command_results.get(client_id, {})
    
    def get_commands_summary(self) -> list:
        summary = []
        seen_action_type = set()

        for command_id, cmd in self.commands.items():

            if cmd.action_type in seen_action_type:
                continue

            seen_action_type.add(cmd.action_type)

            summary.append({
                "action_type": cmd.action_type,
                "command_id": cmd.command_id,
                "client_id": cmd.client_id,
                "send_at": cmd.send_at.strftime("%Y-%m-%d %H:%M:%S") if cmd.send_at else "Non envoyée",
                "created_at": cmd.created_at.strftime("%Y-%m-%d %H:%M:%S"),
            })

        return summary
    
    def get_queued_commands(self, client_id=None):

        if client_id is not None:
            q = self.command_queues.get(client_id)
            if q is None:
                return None
            with q.mutex:
                return list(q.queue)
        
        result = {}
        for cid, q in self.command_queues.items():
            with q.mutex:
                items = list(q.queue)
            if items:
                result[cid] = items
        return result
    
    def get_queued_commands_summary(self, client_id=None):

        queues = self.get_queued_commands(client_id)

        if client_id is not None:
            items = queues
            return [
                {
                    "client_id": cmd.client_id,
                    "command_id": cmd.command_id,
                    "action_type": cmd.action_type,
                    "created_at": cmd.created_at.strftime("%Y-%m-%d %H:%M:%S"),
                    "cancelled": cmd.cancelled,
                }
                for cmd in items
            ]

        summary = []
        for cid, items in queues.items():
            for cmd in items:
                summary.append({
                    "client_id": cid,
                    "command_id": cmd.command_id,
                    "action_type": cmd.action_type,
                    "created_at": cmd.created_at.strftime("%Y-%m-%d %H:%M:%S"),
                    "cancelled": cmd.cancelled,
                })
        return summary
