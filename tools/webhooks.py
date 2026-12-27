"""Sends the sandbox's key events as signed webhooks through Svix.

    $env:SVIX_API_KEY = "..."          (see .env.example; never commit the key)
    python tools/webhooks.py --list
    python tools/webhooks.py tunnel.cave_in '{"nodeId": 42, "radius": 2.0, "ceilingRaise": 0.15, "rubble": 4}'

Needs the svix package (requirements.txt). Every message goes to the Svix application "atomics-physics-engine"
(Svix creates it on first use). Add your customers' endpoints to that application in the Svix dashboard or with
the Svix API; Svix signs each delivery to the Standard Webhooks spec, retries failures and keeps the delivery log.

Event types and the payload fields the sandbox emits:
    tunnel.mined      nodeId, radius, step, amount, ore          (mineTunnel / widenTunnelNode)
    tunnel.cave_in    nodeId, radius, ceilingRaise, rubble       (caveInNaturalNode / widenTunnelNode)
    cave.discovered   key, type, radius, depth, hasMouth         (caveFeatureInCell)
    ore.prospected    density, node                              (prospectAt)
    ore.mined         nodeId, material, count, volume            (ore shard drops from a dig)
"""
import json
import os
import sys
import uuid

from svix.api import ApplicationIn, MessageIn, Svix

APP_UID = "atomics-physics-engine"
APP_NAME = "Atomics Physics Engine"

EVENT_TYPES = {
    "tunnel.mined": ("nodeId", "radius", "step", "amount", "ore"),
    "tunnel.cave_in": ("nodeId", "radius", "ceilingRaise", "rubble"),
    "cave.discovered": ("key", "type", "radius", "depth", "hasMouth"),
    "ore.prospected": ("density", "node"),
    "ore.mined": ("nodeId", "material", "count", "volume"),
}


def make_client(api_key=None):
    """Creates the Svix client from the key or SVIX_API_KEY."""
    key = api_key or os.environ.get("SVIX_API_KEY", "")
    if not key:
        raise SystemExit("SVIX_API_KEY is not set")
    return Svix(key)


def send_event(event_type, payload, event_id=None, client=None, api_key=None):
    """Sends one key event to the Svix application and returns the Svix message."""
    if event_type not in EVENT_TYPES:
        raise ValueError(f"unknown event type: {event_type}")
    if not isinstance(payload, dict):
        raise ValueError("payload must be a JSON object")
    svix = client or make_client(api_key)
    app = svix.application.get_or_create(ApplicationIn(name=APP_NAME, uid=APP_UID))
    return svix.message.create(
        app.id,
        MessageIn(
            event_type=event_type,
            event_id=event_id or str(uuid.uuid4()),
            payload=payload,
        ),
    )


def main(argv):
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0 if argv else 2
    if argv[0] == "--list":
        for name, fields in EVENT_TYPES.items():
            print(f"{name}: {', '.join(fields)}")
        return 0
    if len(argv) > 3:
        print("usage: python tools/webhooks.py EVENT [PAYLOAD_JSON] [EVENT_ID]", file=sys.stderr)
        return 2
    event_type = argv[0]
    payload = json.loads(argv[1]) if len(argv) > 1 else {}
    event_id = argv[2] if len(argv) > 2 else None
    try:
        message = send_event(event_type, payload, event_id)
    except ValueError as err:
        print(err, file=sys.stderr)
        return 2
    print(message.id, message.event_type)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))