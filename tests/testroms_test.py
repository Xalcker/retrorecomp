#!/usr/bin/env python3
"""Las demos de scene.org (shared/testroms.py) cuando un espejo no responde, con servidores de mentira en esta máquina:
  python3 tests/testroms_test.py
No baja nada de Internet.
"""
import contextlib
import hashlib
import http.server
import io
import os
import socket
import sys
import tempfile
import threading
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "shared"))
import rr  # noqa: E402
import testroms as t  # noqa: E402

DEMO = b"demo de mentira"
MEMORIA = io.BytesIO()
with zipfile.ZipFile(MEMORIA, "w") as z:
    z.writestr("dentro.bin", DEMO)
ZIP = MEMORIA.getvalue()
SUMA = hashlib.sha256(ZIP).hexdigest()


class Espejo(http.server.BaseHTTPRequestHandler):
    """/bien/ da el zip; /otro/, un archivo distinto; /caido/, un 503; /corta/, la mitad; lo demás, un 404"""

    def do_GET(self):
        que = self.path.split("/")[1]
        datos = {"bien": ZIP, "corta": ZIP, "otro": b"esto no es el zip"}.get(que)
        if datos is None:
            self.send_error(503 if que == "caido" else 404)
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(datos)))
        self.end_headers()
        self.wfile.write(datos[:len(datos) // 2] if que == "corta" else datos)

    def log_message(self, *a):
        pass


def puerto_cerrado():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    rr.utf8()
    fallas = 0
    servidor = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Espejo)
    threading.Thread(target=servidor.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{servidor.server_port}"
    nadie = f"http://127.0.0.1:{puerto_cerrado()}/"
    bien, otro, caido, corta, no_esta = (f"{base}/{x}/" for x in ("bien", "otro", "caido", "corta", "no"))
    # nombre, espejos, DEMOS_OPCIONALES, código de `ejecutar`, si queda la demo, si queda anotada en SIN_BAJAR
    casos = (
        ("el primer espejo responde", (bien, nadie), "", 0, True, False),
        ("el primero no responde y el segundo sí", (nadie, bien), "", 0, True, False),
        ("un 503 y luego uno que responde", (caido, bien), "1", 0, True, False),
        ("un archivo distinto y luego el bueno", (otro, bien), "1", 0, True, False),
        ("una descarga cortada y luego una completa", (corta, bien), "", 0, True, False),
        ("ninguno responde", (nadie, caido), "", 1, False, False),
        ("ninguno responde, con las demos opcionales", (nadie, caido), "1", 0, False, True),
        ("todas cortadas, con las demos opcionales", (corta, corta), "1", 0, False, True),
        ("un archivo distinto es falla aunque sean opcionales", (nadie, otro), "1", 1, False, False),
        ("un 404 es falla aunque sean opcionales", (nadie, no_esta), "1", 1, False, False),
    )
    raiz = os.getcwd()
    for nombre, espejos, opcionales, codigo, queda, anotada in casos:
        with tempfile.TemporaryDirectory() as d:
            os.chdir(d)
            try:
                os.makedirs("build")
                t.SCENE = espejos
                os.environ["DEMOS_OPCIONALES"] = opcionales
                salida = io.StringIO()
                with contextlib.redirect_stdout(salida):
                    c = t.ejecutar(lambda: t.demo_scene("a/demo.zip", SUMA, "dentro.bin", "demo.bin"))
                demo = os.path.isfile("testroms/demos/demo.bin") and open("testroms/demos/demo.bin", "rb").read() == DEMO
                ok = (c == codigo and demo == queda and os.path.exists(t.SIN_BAJAR) == anotada
                      and ("::warning" in salida.getvalue()) == anotada and not os.path.exists("build/demo.zip")
                      and os.path.exists("testroms/demos/demo.bin") == queda)
            finally:
                os.chdir(raiz)
        print(f"{'ok   ' if ok else 'FALLA'} {nombre}")
        if not ok:
            fallas += 1
            print(salida.getvalue())
    servidor.shutdown()
    print(f"testroms_test: {len(casos) - fallas} de {len(casos)}")
    return 1 if fallas else 0


if __name__ == "__main__":
    sys.exit(main())
