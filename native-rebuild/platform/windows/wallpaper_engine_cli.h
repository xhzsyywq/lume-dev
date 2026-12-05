#pragma once

#include <string>
#include <vector>

// Driving the Wallpaper Engine executable.
//
// The engine is the renderer; Lume only forwards its documented command line so
// the engine opens a project on a monitor. Nothing here writes to a Steam library,
// and a failure is reported rather than retried: a missing engine or a refused
// command is the user's to see, not something to paper over.

namespace lume::platform::windows {

// Runs <executable> with the given arguments, hidden, and waits up to timeoutMs for
// the control process to exit. Returns false and fills error on spawn failure,
// timeout or a non-zero exit code.
bool RunEngineCommand(const std::string& executable, const std::vector<std::string>& arguments,
                      unsigned timeoutMs, std::string& error);

}  // namespace lume::platform::windows
