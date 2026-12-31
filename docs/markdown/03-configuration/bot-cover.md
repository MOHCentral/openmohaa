# Bot combat cover

Set `g_bot_cover 1` on the server to let bots with ranged weapons take nearby
cover during a firefight. The setting defaults to `0` and can be changed during
play.

After taking bullet damage from its current target, a bot can look for cover
once its normal reaction delay has elapsed and it can see the target. It samples
nearby positions and checks for a walkable route and an obstruction between the
target and the bot's head and torso.

The bot stops firing while moving to cover and pauses briefly on arrival. It
resumes normal combat when the pause ends, the move fails, or the target changes.
Each search has a short cooldown. If the bot finds no suitable position, it
continues fighting normally.
