#!/usr/bin/env python3
"""When the marketplace's listing ends. After that day no car installs or updates a plugin, so a new one is signed before it.

    market/ends.py [--within 30] [LISTING.mender or its https address]
        says the day; exits 1 when it is `within` days or fewer from now, or when the listing cannot be read

.github/workflows/listing-ends.yml runs it daily for the public one and opens an issue. It reads what is public and needs no key: that
the signature is right is the car's to check.
"""
import argparse
import datetime
import io
import json
import sys
import tarfile
import urllib.request

PUBLIC = "https://raw.githubusercontent.com/ivx-dev/ivx-plugins/main/market/marketplace.mender"


def listing(raw):
    """marketplace.json out of the Mender artifact: a tar, in it data/0000.tar.gz, in that the file."""
    with tarfile.open(fileobj=io.BytesIO(raw)) as artifact:
        data = next(m for m in artifact if m.name.startswith("data/0000.tar"))
        with tarfile.open(fileobj=io.BytesIO(artifact.extractfile(data).read())) as files:
            return json.load(files.extractfile("marketplace.json"))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--within", type=int, default=30, metavar="DAYS")
    p.add_argument("listing", nargs="?", default=PUBLIC)
    a = p.parse_args()
    try:
        if a.listing.startswith("https://"):
            with urllib.request.urlopen(a.listing, timeout=60) as answer:
                raw = answer.read(1 << 20)
        else:
            with open(a.listing, "rb") as f:
                raw = f.read()
        its = listing(raw)
        end = datetime.date.fromisoformat(its["valid_until"])
        left = (end - datetime.datetime.now(datetime.timezone.utc).date()).days
        number = int(its["number"])
    except Exception as e:  # whatever it is, nobody knows the day
        sys.exit(f"the marketplace's listing cannot be read: {type(e).__name__}: {e}")
    if left > a.within:
        print(f"the marketplace's listing {number} is valid until {end}, {left} days")
        return
    when = f"ends on {end}, in {left} days" if left >= 0 else f"ended on {end}"
    sys.exit(f"the marketplace's listing {number} {when}: sign a new one, with a higher number (market/README.md)")


if __name__ == "__main__":
    main()
