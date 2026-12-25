# Native storyboard controls

The SDL2 legacy and modern OpenGL plugins implement these Graphics APIs:

| Command | Arguments | Result |
| --- | --- | --- |
| GUI_Storyboard | Name, Project, Engine | Enqueue a native board inside the current GUI window |
| GUI_Storyboard_Command | Name, Action, Value | Result string; empty on error |
| GUI_Storyboard_Value | Name, Field | Read status, graph JSON, selection, counts or worker output |
| GUI_Storyboard_Close | Name | Save pending metadata and stop the worker; 1 on success, 0 on save failure |

Project is a folder or App.json path. Engine is the real Appeal executable,
available to scripts as Appeal_Executable. Command Open explicitly switches an
existing control to a different project; an unsaved graph refuses the switch.
The initial Project argument is consumed only when initializing the control.

Model, persistence, file lifecycle, test worker and UI rendering are separated in
Storyboard_Model.h, Storyboard_Session.h and Storyboard_UI.h. The shared UI header
is compiled into both graphics backends so they use identical editing behavior.
The runtime does not use Python or Tk. Older plugins without these exports report
an unsupported-control error when a script calls the new API.

The normal Appeal app is Apps/Utility/Storyboard; its README documents all
actions/fields, storage, the manual testing context, examples and limitations.
The control can be embedded by any Appeal host with a GUI frame loop; Game Editor
includes it as a dockable Components panel. Hosts should call Close when their
panel shuts down, and handle a zero result by showing the Error value so unsaved
edits remain recoverable in the active control.

New nodes extend the timeline to the right. The Arrange timeline button (or
GUI_Storyboard_Command with Action Arrange_Timeline and an empty Value) arranges
existing positions without changing node IDs, scripts, links or conditions. The
button also fits the graph into the available board; save to persist the layout.
