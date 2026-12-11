from dataclasses import dataclass, field
import datetime

@dataclass
class CommandResult:
    client_id: str
    command_id: str
    result: str
    status: str
    completed_at: datetime.datetime = field(default_factory=datetime.datetime.now)
