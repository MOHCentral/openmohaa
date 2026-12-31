# Bot grenade lead

Use `set g_bot_grenade_lead 1` in the server configuration or console to let
bots lead moving enemies with primary grenade throws. At the default of `0`,
bots aim at the enemy's current position.

A bot estimates horizontal enemy movement from consecutive frames with a clear
view. It accounts for the remaining charge, stock release animation and
estimated projectile flight. Stationary targets and implausibly fast position
changes use direct aim. If sight breaks during a charge, the bot lets the
normal release finish while facing its last aim point.
