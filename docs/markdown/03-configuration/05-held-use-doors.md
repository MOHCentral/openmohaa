# Hold use for doors

`cl_holdusedoors` is an optional per-player setting for opening a door while
walking into reach with the use key held. It is off by default. Enter
`set cl_holdusedoors 1` in the OpenMoHAA console to enable it, or set it to `0`
to return to ordinary press-to-use behavior. The client saves the setting and
sends it to the server through userinfo.

The initial key press still uses the normal interaction path. While held, a
door can receive one additional use event if no door was used on that press.
The next door interaction requires releasing and pressing use again. Bombs,
vehicles, turrets, and other objects keep their press-to-use behavior. The
player-state network format is unchanged.
