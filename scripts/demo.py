"""Readable Phase 2 walkthrough, using only the actual CLI and standard library."""
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
BINARY = ROOT / "build" / ("bminor.exe" if os.name == "nt" else "bminor")

def get(mode, filename, *args):
    result = subprocess.run([str(BINARY), mode, str(ROOT/"examples"/filename), *map(str,args)],
                            capture_output=True, text=True, encoding="utf-8", timeout=10)
    if result.returncode not in (0,1):
        raise RuntimeError(result.stderr)
    return json.loads(result.stdout)

def location(loc):
    return f"{loc['line']}:{loc['column']}"

def tree(data, i=0, indent=""):
    scope = data["scopes"][i]
    print(f"{indent}{scope['kind']} scope #{i}")
    for sid in scope["symbols"]:
        s = data["symbols"][sid]
        print(f"{indent}  [{s['kind']}] {s['name']}: {s['type']} @ {location(s['definition_loc'])}")
        if s["references"]:
            print(indent + "    uses: " + ", ".join(location(r["location"]) for r in s["references"]))
    for child in scope["children"]:
        tree(data,child,indent+"  ")

def suggestions(data):
    print(f"context={data['context']}, prefix={data['prefix']!r}, expected={data['expected_type']}")
    for s in data["suggestions"]:
        print(f"  {s['name']:18} {s['kind']:10} {s['type']} (rank {s['rank']})")

def main():
    if not BINARY.is_file():
        raise SystemExit("Build the compiler first (make or scripts/build-and-test.ps1).")
    print("=== Symbol table and lexical scope ===")
    tree(get("--symbols","semantic-demo.bminor"))
    print("\n=== Structured diagnostics (all three analysis phases) ===")
    for d in get("--diagnostics","semantic-errors.bminor"):
        print(f"{location(d):>6} {d['severity']:7} {d['phase']:8} {d['message']}")
    print("\n=== Prefix and scope completion (incomplete code) ===")
    suggestions(get("--complete","complete-prefix.bminor",4,8))
    print("\n=== Argument-type ranking (incomplete call) ===")
    suggestions(get("--complete","complete-call.bminor",5,15))
    print("\n=== Type completion ===")
    suggestions(get("--complete","complete-type.bminor",2,16))
    print("\n=== Hover (inner g shadows outer g) ===")
    s=get("--hover","semantic-demo.bminor",10,13)
    print(f"{s['name']}: {s['type']} ({s['kind']}) declared at {location(s['definition_loc'])}")

if __name__ == "__main__":
    main()
