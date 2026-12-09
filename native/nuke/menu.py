import platform

import nuke

if (nuke.NUKE_VERSION_MAJOR, nuke.NUKE_VERSION_MINOR) == (17, 1) and platform.system() == "Darwin" and platform.machine() == "arm64":
    menu = nuke.menu("Nodes")
    menu.addCommand("Keyer/CorridorKey2 (Native Frame)", "nuke.createNode('CorridorKey2')")
    menu.addCommand("Keyer/CorridorKey2 (Temporal Shot - Mac)", "import ck2_shot; ck2_shot.create()")
