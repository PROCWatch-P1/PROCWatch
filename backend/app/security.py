"""Password hashing (scrypt), login tokens (JWT) and role checks."""
import hashlib
import hmac
import os
import time

import jwt
from fastapi import Depends
from fastapi.security import HTTPAuthorizationCredentials, HTTPBearer

from . import config
from .errors import ApiError

bearer = HTTPBearer(auto_error=False)
_SCRYPT = {"n": 2**14, "r": 8, "p": 1}


def hash_password(password: str) -> str:
    salt = os.urandom(16)
    digest = hashlib.scrypt(password.encode(), salt=salt, **_SCRYPT)
    return f"{salt.hex()}${digest.hex()}"


def verify_password(password: str, stored: str) -> bool:
    salt, digest = stored.split("$")
    actual = hashlib.scrypt(password.encode(), salt=bytes.fromhex(salt), **_SCRYPT)
    return hmac.compare_digest(actual.hex(), digest)


def make_token(user_id: int) -> str:
    expires = int(time.time()) + config.TOKEN_HOURS * 3600
    return jwt.encode({"sub": str(user_id), "exp": expires}, config.JWT_SECRET, "HS256")


def current_user(cred: HTTPAuthorizationCredentials | None = Depends(bearer)) -> dict:
    from .db import connect  # imported here to avoid a cycle

    if cred is None:
        raise ApiError(401, "UNAUTHENTICATED", "Sign in first")
    try:
        user_id = int(
            jwt.decode(cred.credentials, config.JWT_SECRET, algorithms=["HS256"])["sub"]
        )
    except (jwt.PyJWTError, KeyError, ValueError):
        raise ApiError(401, "UNAUTHENTICATED", "Your session has expired")
    with connect() as conn:  # the role is read fresh, never trusted from the client
        user = conn.execute(
            "SELECT u.id, u.username, r.name AS role FROM users u "
            "JOIN roles r ON r.id = u.role_id WHERE u.id = %s",
            (user_id,),
        ).fetchone()
    if not user:
        raise ApiError(401, "UNAUTHENTICATED", "Unknown user")
    return user


def admin_user(user: dict = Depends(current_user)) -> dict:
    if user["role"] != "admin":
        raise ApiError(403, "FORBIDDEN", "Only an administrator can do this")
    return user
