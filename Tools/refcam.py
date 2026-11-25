"""concept/03 reference camera in UE space + capture helper."""
import math, sys
sys.path.insert(0, __file__.rsplit("/", 1)[0])
import mcp

def s2u(x, y, z):  # sim m -> UE cm (X east, Y south, Z up)
    return (x * 100.0, -z * 100.0, y * 100.0)

POS, LOOK = (-9.35, 1.75, 26.5), (15.8, 5.2, 15.3)

def pose(pos=POS, look=LOOK):
    p, l = s2u(*pos), s2u(*look)
    d = [l[i] - p[i] for i in range(3)]
    yaw = math.degrees(math.atan2(d[1], d[0]))
    pitch = math.degrees(math.atan2(d[2], math.hypot(d[0], d[1])))
    return p, (pitch, yaw, 0.0)

if __name__ == "__main__":
    mcp.connect()
    p, r = pose()
    print("pose", p, r)
    print(mcp.shot(sys.argv[1], p, r))
