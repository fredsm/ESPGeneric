"""Use the host compiler and ESP-IDF mbedTLS sources. No device needed."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile


def verify(source, build):
    root = Path(__file__).resolve().parents[1]
    lock = root / "components/eg_lock"
    resources = root / "components/eg_resources"
    run = subprocess.check_call
    run(["cmake", "-S", source, "-B", build, "-G", "Ninja", "-DENABLE_TESTING=OFF",
         "-DENABLE_PROGRAMS=OFF", "-DMBEDTLS_FATAL_WARNINGS=OFF", "-DCMAKE_BUILD_TYPE=Release",
         f"-DPython3_EXECUTABLE={sys.executable}"])
    run(["cmake", "--build", build, "--target", "mbedcrypto", "-j", "4"])
    with tempfile.TemporaryDirectory() as work:
        for provider in ("openssl", "mbed"):
            args = [os.environ.get("CC", "cc"), "-std=c11", "-I", lock / "include",
                    "-I", resources / "include", root / "tests/private_exchange.c", lock / "eg_lock.c",
                    resources / "eg_resource_contract.c", resources / "eg_resource_budget.c"]
            if provider == "mbed":
                args += ["-DEG_MBED_HOST", "-I", source / "include", build / "library/libmbedcrypto.a"]
                if os.name == "nt":
                    args.append("-lbcrypt")
            run([*args, "-lcrypto", "-pthread", "-o", provider + ".exe"], cwd=work)
        for order in (("openssl", "mbed", "openssl"), ("mbed", "openssl", "mbed")):
            for step, provider in enumerate(order):
                run([Path(work) / (provider + ".exe"), str(step)], cwd=work)
            print(" -> ".join(order), "PIN, Vault, tamper and rotation passed")


if __name__ == "__main__":
    verify(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
