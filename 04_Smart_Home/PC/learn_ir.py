#!/usr/bin/env python3
"""Optional: learn one own remote button into a local hex file; never transmits IR."""
import argparse
from pathlib import Path
import time
import broadlink
from broadlink.exceptions import ReadError, StorageError

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("host")
    p.add_argument("output",type=Path)
    a=p.parse_args()
    if a.output.exists():
        p.error("Output exists; use a different filename.")
    remote=broadlink.hello(a.host)
    if not remote.auth():
        p.error("Local RM4 mini authorization failed.")
    remote.enter_learning()
    print("Point the original remote at RM4 mini and briefly press the desired button.")
    for _ in range(20):
        time.sleep(1)
        try:
            packet=remote.check_data()
        except (ReadError,StorageError):
            continue
        if packet:
            with a.output.open("x",encoding="ascii") as f:
                f.write(packet.hex()+"\n")
            print("Saved",a.output)
            return
    raise SystemExit("No IR packet received.")
if __name__=="__main__":
    main()

