#!/usr/bin/env python3
"""Minimal client for the Unreal MCP server (HTTP, loopback only).

  mcp.py toolsets
  mcp.py describe <toolset>
  mcp.py call <toolset> <tool> '<json args>'
  mcp.py script <file.py>        run a Python file through ProgrammaticToolset.execute_tool_script
"""
import json, sys, urllib.request

URL = "http://127.0.0.1:8000/mcp"
HDR = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
_sid = None
_n = 0


def rpc(method, params=None, notify=False, timeout=600):
    global _sid, _n
    body = {"jsonrpc": "2.0", "method": method}
    if params is not None:
        body["params"] = params
    if not notify:
        _n += 1
        body["id"] = _n
    h = dict(HDR)
    if _sid:
        h["Mcp-Session-Id"] = _sid
    req = urllib.request.Request(URL, json.dumps(body).encode(), h)
    with urllib.request.urlopen(req, timeout=timeout) as r:
        _sid = r.headers.get("Mcp-Session-Id", _sid)
        raw = r.read().decode()
    return json.loads(raw) if raw.strip() else None


def connect():
    rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                       "clientInfo": {"name": "ashen-m3", "version": "1"}})
    rpc("notifications/initialized", notify=True)


def text(resp):
    r = resp.get("result", resp)
    out = "".join(c.get("text", "") for c in r.get("content", []))
    return out, bool(r.get("isError"))


def call(toolset, tool, args=None):
    a = {"tool_name": tool, "arguments": args or {}}
    if toolset:
        a["toolset_name"] = toolset
    return text(rpc("tools/call", {"name": "call_tool", "arguments": a}))


def unwrap(s):
    """Tool results are JSON {"returnValue": ...}; return the value when possible."""
    try:
        v = json.loads(s)["returnValue"]
    except Exception:
        return s
    if isinstance(v, str):
        try:
            return json.loads(v)
        except Exception:
            return v
    return v


def shot(path, loc=None, rot=None):
    """CaptureViewport -> PNG file. loc=(x,y,z) cm, rot=(pitch,yaw,roll) degrees; omit to use the viewport camera."""
    import base64
    args = {"annotations": {"gridSpacing": 0, "gridExtent": 0, "gridHeight": 0, "maxLabelDistance": 0,
                            "classFilter": {"refPath": "/Script/Engine.Actor"}, "maxLabels": 0}}
    if loc is None:
        cam = unwrap(call("EditorToolset.EditorAppToolset", "GetCameraTransform")[0])
        args["captureTransform"] = cam
    else:
        args["captureTransform"] = {"location": dict(zip("xyz", loc)),
                                    "rotation": dict(zip(("pitch", "yaw", "roll"), rot or (0, 0, 0)))}
    t, err = call("EditorToolset.EditorAppToolset", "CaptureViewport", args)
    if err:
        raise RuntimeError(t[:600])
    v = unwrap(t)
    img = v["image"] if "image" in v else v
    open(path, "wb").write(base64.b64decode(img["data"]))
    return path


if __name__ == "__main__":
    connect()
    cmd = sys.argv[1]
    if cmd == "toolsets":
        print(text(rpc("tools/call", {"name": "list_toolsets", "arguments": {}}))[0])
    elif cmd == "describe":
        print(text(rpc("tools/call", {"name": "describe_toolset", "arguments": {"toolset_name": sys.argv[2]}}))[0])
    elif cmd == "call":
        t, err = call(sys.argv[2], sys.argv[3], json.loads(sys.argv[4]) if len(sys.argv) > 4 else {})
        print(("ERROR: " if err else "") + t)
    elif cmd == "shot":
        a = sys.argv
        print(shot(a[2], tuple(map(float, a[3].split(","))) if len(a) > 3 else None,
                   tuple(map(float, a[4].split(","))) if len(a) > 4 else None))
    elif cmd == "script":
        code = open(sys.argv[2]).read()
        t, err = call("editor_toolset.toolsets.programmatic.ProgrammaticToolset", "execute_tool_script", {"script": code})
        print(("ERROR: " if err else "") + t)
