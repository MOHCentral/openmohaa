# Console history

Set `con_historyPersist 1` to remember up to 20 commands across restarts. The default is off.
Each game and config profile uses its own `configs/console-history-*.txt` under the home config directory.
Setting the option back to zero stops reads and writes. Delete the file to remove saved entries.

The console remembers these commands without arguments.

- `bindlist`, `clear`, `cmdlist`, `cvarlist`, `maplist`, `meminfo`, `path`, `version`

It also remembers numeric `set` and `seta` commands for `com_maxfps`, `r_fullscreen`, `s_musicvolume`, `s_volume` and `sensitivity`.
Use lowercase names and single spaces, for example `seta sensitivity 2.5`.
Other commands, including chat, stay in memory. Loading history never runs commands.
