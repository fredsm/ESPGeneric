"""Publish bounded authenticated GPS snapshots from a configured HTTPS peer."""
import hashlib
import hmac
import http.client
import os
from pathlib import Path
import ssl
import sys
import tempfile
import time
from urllib.parse import urlsplit


def receive(endpoint, token, factory=http.client.HTTPSConnection):
    url = urlsplit(endpoint)
    if (url.scheme != 'https' or not url.hostname or url.username is not None
            or url.fragment or url.query or not token or not token.isprintable()):
        raise ValueError("Invalid GPS provider configuration")
    conn = factory(url.hostname, url.port, timeout=2, context=ssl.create_default_context())
    try:
        conn.request("GET", url.path or "/", headers={"Authorization": "Bearer " + token,
                     "Accept": "application/json, text/plain", "Cache-Control": "no-cache"})
        response = conn.getresponse()
        if response.status != 200:
            raise ValueError("GPS provider unavailable")
        data = response.read(385)
        if not 0 < len(data) <= 384 or data[:1] not in (b"{", b"$"):
            raise ValueError("Invalid GPS response")
        return data
    finally:
        conn.close()


def publish(dest, key, data):
    if len(key) != 32:
        raise ValueError("Expected a 32-byte key")
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as temp:
        path = Path(temp.name)
        temp.write(hmac.digest(key, data, hashlib.sha256) + data)
    try:
        os.replace(path, dest)
    finally:
        path.unlink(missing_ok=True)


def main():
    try:
        endpoint, token = os.environ["EG_GPS_URL"], os.environ["EG_GPS_TOKEN"]
        key = bytes.fromhex(os.environ["EG_GPS_KEY"])
        if len(key) != 32 or len(sys.argv) != 2:
            raise ValueError
        dest = Path(sys.argv[1])
    except (KeyError, ValueError):
        sys.exit("Configure EG_GPS_URL, EG_GPS_TOKEN and EG_GPS_KEY and specify a snapshot path")
    while True:
        try:
            publish(dest, key, receive(endpoint, token))
        except (OSError, ValueError, http.client.HTTPException):
            print("GPS update unavailable", file=sys.stderr)
        time.sleep(0.8)


if __name__ == "__main__":
    main()
