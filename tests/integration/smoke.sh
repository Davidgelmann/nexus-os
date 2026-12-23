#!/usr/bin/env bash
# Starts all components together and takes pictures.
for name in background panel dock launcher notifications; do
    start "$name"
done
sleep 1
windows
picture desktop
component launcher Toggle
sleep 1
picture launcher
