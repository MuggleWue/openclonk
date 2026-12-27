"""A web server with encryption for the test of the app in the simulator.

It has a certificate of an authority made up for the test. The app may only
talk to it once the simulator trusts this authority. Needs openssl.
"""
import http.server
import ssl
import subprocess
import threading
from pathlib import Path

LEAF = """basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature,keyEncipherment
extendedKeyUsage=serverAuth
subjectAltName=DNS:localhost
"""


def make_certificates(folder):
    """Return the paths of the authority, the certificate of localhost and its key."""
    folder = Path(folder)

    def openssl(*args):
        subprocess.run(["openssl", *map(str, args)], cwd=folder, check=True, capture_output=True)
    (folder / "ca.cnf").write_text(
        "[req]\ndistinguished_name=dn\nx509_extensions=ca\nprompt=no\n[dn]\nCN=OpenClonk test authority\n"
        "[ca]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign,cRLSign\nsubjectKeyIdentifier=hash\n")
    (folder / "leaf.cnf").write_text(LEAF)
    openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-sha256", "-days", 30, "-config", "ca.cnf", "-keyout", "ca.key", "-out", "ca.pem")
    openssl("req", "-new", "-newkey", "rsa:2048", "-nodes", "-config", "ca.cnf", "-subj", "/CN=localhost", "-keyout", "leaf.key", "-out", "leaf.csr")
    openssl("x509", "-req", "-sha256", "-days", 30, "-in", "leaf.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-set_serial", 2,
            "-extfile", "leaf.cnf", "-out", "leaf.pem")
    return folder / "ca.pem", folder / "leaf.pem", folder / "leaf.key"


class SecureServer:
    """Answers every request like a list of games without a game."""

    def __init__(self, certificate, key):
        self.requests = []  # (path, headers) of each
        self.connections = 0  # also refused ones

        class Handler(http.server.BaseHTTPRequestHandler):
            def do_GET(handler):
                self.requests.append((handler.path, dict(handler.headers)))
                handler.send_response(200)
                handler.send_header("Content-Type", "text/plain; charset=UTF-8")
                handler.send_header("Content-Length", "0")
                handler.end_headers()

            def log_message(handler, *args):
                pass

        class Server(http.server.ThreadingHTTPServer):
            daemon_threads = True

            def process_request(server, request, client_address):
                self.connections += 1
                super().process_request(request, client_address)

            def handle_error(server, request, client_address):
                pass  # (refused certificates end up here)

        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(certificate, key)
        self.server = Server(("127.0.0.1", 0), Handler)
        # The handshake is done in the thread of the connection, not while accepting it
        self.server.socket = context.wrap_socket(self.server.socket, server_side=True, do_handshake_on_connect=False)
        self.url = f"https://localhost:{self.server.server_port}/league.php"
        threading.Thread(target=self.server.serve_forever, daemon=True).start()

    def close(self):
        self.server.shutdown()
        self.server.server_close()
