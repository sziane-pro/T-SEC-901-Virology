from flask import jsonify, g
import uuid

def api_error(code: int, message: str):
    """
    Génère une réponse d'erreur JSON standardisée.
    """
    return jsonify({
        "error": {
            "code": code,
            "message": message,
            "request_id": getattr(g, 'request_id', 'unknown')
        }
    }), code
