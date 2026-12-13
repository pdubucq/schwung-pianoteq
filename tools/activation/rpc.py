"""Minimal JSON-RPC client for Pianoteq's --serve (runs on the Move's python3).

Usage: python3 rpc.py <method> [json params]
Prints the JSON reply; exits non-zero if the server cannot be reached.
"""
import json
import sys
import urllib.request

params = json.loads(sys.argv[2]) if len(sys.argv) > 2 else []
body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": sys.argv[1], "params": params}).encode()
request = urllib.request.Request("http://127.0.0.1:8081/jsonrpc", body, {"Content-Type": "application/json"})
print(urllib.request.urlopen(request, timeout=60).read().decode())
