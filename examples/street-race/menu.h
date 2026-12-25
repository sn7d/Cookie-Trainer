// The addon's pages in Cookie Trainer's menu, and its hotkeys.
#pragma once
namespace menu {
void start();
void tick();
void tracksChanged();  // a track was recorded: the Tracks page needs a new row
}  // namespace menu
