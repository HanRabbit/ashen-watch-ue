#!/bin/bash
# Experimental Mac/Metal inline GI + reflections. Same campaign, settings and save.
# High/Low and unsupported devices still use their normal fallback.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
exec "$here/Play-ThreePlayable.command" -AshHardwareShadows '-DPCVars=r.Lumen.HardwareRayTracing=1' "$@"
