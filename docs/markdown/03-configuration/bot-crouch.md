# Bot crouching under low ceilings

`g_bot_crouch` is a server setting that defaults to `0`. Add
`set g_bot_crouch 1` to the server configuration or enter it in the server
console to enable automatic crouching. Set it back to `0` to disable it.

A moving bot ducks when an obstacle blocks its standing hull and its crouched
hull can pass. It stays crouched under the ceiling and stands again when
there is room. This check applies to movement along routes supplied by the
bot navigation system.
