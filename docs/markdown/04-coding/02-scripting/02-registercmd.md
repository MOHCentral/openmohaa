# Script commands

`registercmd` binds a command name to a label in the current script (or to a `file::label` reference). The command also returns a value when used in an assignment.

```cpp
main:
    local.registered = registercmd "example_command" on_example
    // Statement form without a return value
    // registercmd "example_command" on_example
end

on_example local.first local.second:
    println "example_command arguments " local.first " " local.second
end
```

The assignment returns `1` when registration succeeds. Names are case insensitive. Registering the same name again replaces its label. Passing `NIL` returns `0` and leaves any existing handler in place. An empty name, a name with whitespace or `;`, or a name reserved by a built-in game command is rejected with a script error. Core engine commands such as `status` keep their built-in behavior, so choose a unique name.

The server calls the label once per matching command. Its parameters are the command arguments in order, without the command name. For a client command, `self` is the player. For a dedicated server console command, `self` is null. Use ordinary script label parameters (`local.first`, `local.second`, and so on) to read the arguments. Any connected player can invoke a registered command. Check the caller and arguments in the handler before performing privileged actions.

Registrations last for the map. A full map change or server shutdown clears them. A same-map round restart keeps them while the map's scripts remain loaded.
