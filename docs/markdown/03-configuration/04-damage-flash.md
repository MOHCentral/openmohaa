# Damage flash intensity

`cl_damageflash` controls the intensity of the red screen flash after taking
damage. The default is `1`, which keeps the usual flash. Set it to a value
between `0` and `1` in the console, for example `set cl_damageflash 0.25` for
a lighter flash or `set cl_damageflash 0` to hide it. The setting is saved in
the OpenMoHAA client profile and sent as a per-player preference to the server.

The game module applies the setting in single-player and on servers that
support it. Older servers continue to send their usual flash. Damage, health,
view movement and cinematic fades stay unchanged. The game keeps its usual
water and lava effects. Existing clients retain the usual flash without sending
the setting. The player-state network format is unchanged.
