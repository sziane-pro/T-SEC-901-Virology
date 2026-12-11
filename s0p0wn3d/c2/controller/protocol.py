from dataclasses import dataclass, asdict
from typing import Optional

@dataclass
class RegisterRequest:
    client_id: str
    shared_key: str
    ip_private: str

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class RegisterResponse:
    status: str
    session_token: str

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class BeaconRequest:
    client_id: str

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class BeaconResponse:
    command_id: str
    command: str

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class CommandResult:
    command_id: str
    command_response: str
    status: str

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class UploadChunkRequest:
    upload_id: str
    chunk_index: int
    chunk_total: int
    file_name: str
    data: str                    
    sha256: Optional[str] = None 

    def to_dict(self) -> dict:
        return asdict(self)

@dataclass
class UploadResponse:
    status: str                  
    message: str = ""
    received: int = 0
    total: int = 0

    def to_dict(self) -> dict:
        return asdict(self)