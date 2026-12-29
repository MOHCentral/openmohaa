# Waiting for a player's state

`waitForState` is a legacy player command that sets a state name and returns
immediately. It clears that name when either the torso or the legs enters a
state with the given prefix. Scripts that already use it keep that behavior.

Use the new `waitforplayerstate` command to suspend a script thread until a
specific state becomes active. Give `torso` or `legs` first, then the full
state name. The part and state comparisons ignore case. The state name must
match exactly. If that state is already active, the command returns at once.
Each call resumes once. If the player or waiting thread is removed, the wait
registration is cleaned up with the normal script notification lifecycle.

```c
main:
    level waittill playerspawn
    local.player = $player[1]
    local.player thread await_raise
end

await_raise:
    self waitforplayerstate torso RAISE_WEAPON
    println "Player entered RAISE_WEAPON"
end
```

For a legs state, use `self waitforplayerstate legs CROUCH_IDLE`. The command
waits on the selected player's state and body part only.
