#!/usr/bin/env python3
"""Insert the ModMenu bootstrap into PvZ2GameActivity.onCreate (after super.onCreate).

libPVZ2.so and libSnowie.so are loaded in the activity's <clinit>, so by the time
onCreate runs both libraries are in memory. ModMenu.start() then loads libAltverZMod.so,
whose init thread waits an extra 3 s before it installs hooks.
"""
import glob, os, sys

CALL = "    invoke-static {p0}, Lcom/altverz/mod/ModMenu;->start(Landroid/app/Activity;)V\n"
SUPER = "Lcom/popcap/SexyAppFramework/SexyAppFrameworkActivity;->onCreate(Landroid/os/Bundle;)V"

def main(work):
    hits = glob.glob(os.path.join(work, "smali*", "com", "popcap", "PvZ2", "PvZ2GameActivity.smali"))
    if len(hits) != 1:
        sys.exit("PvZ2GameActivity.smali not found exactly once: %r" % hits)
    path = hits[0]
    src = open(path, encoding="utf-8").read()
    if "Lcom/altverz/mod/ModMenu;->start" in src:
        print("already injected:", path); return
    start = src.index(".method public onCreate(Landroid/os/Bundle;)V")
    end = src.index(".end method", start)
    body = src[start:end]
    i = body.index(SUPER)
    i = body.index("\n", i) + 1
    body = body[:i] + "\n" + CALL + body[i:]
    open(path, "w", encoding="utf-8").write(src[:start] + body + src[end:])
    print("injected ModMenu.start into", path)

if __name__ == "__main__":
    main(sys.argv[1])
