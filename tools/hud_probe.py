import struct, sys

path = sys.argv[1] if len(sys.argv) > 1 else r"gameloft/games/GloftR6HP/data/menus/HUD1.array"
d = open(path, 'rb').read()
names = sys.argv[2:] or ["Thumbstick_camera", "Thumbstick_camera_base", "Fire", "crouch",
                         "iron_sight", "Weapon0", "tutorial_move_camera"]
for name in names:
    b = name.encode()
    i = d.find(b)
    if i < 0:
        print(name, 'absent')
        continue
    # record header seems to be 24 bytes before the name; dump a window
    start = max(0, i - 24)
    win = d[start:i + 96]
    print('== %s at 0x%x' % (name, i))
    print('   before:', ' '.join('%02x' % c for c in d[max(0, i - 24):i]))
    after = d[i + len(b) + 1:i + len(b) + 1 + 64]
    ints = struct.unpack('<16i', after)
    print('   after :', ints)
