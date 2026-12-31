# Item zoom artwork

The Spy Camera uses `textures/hud/cameraoverlay`. Binoculars use
`textures/hud/binocularsoverlay`, and the KAR98 sniper keeps its top and bottom
scope artwork. Other items with a zoom value from 1 through 30 use the standard
`textures/hud/zoomoverlay` unless optional item artwork is available.

To provide item artwork, add a full-screen image or shader named
`textures/hud/zoom_<item name>` to the mod. Lowercase the item's displayed name
and replace each run of spaces or punctuation with `_`. For example, an item
named `Custom Scope` looks for `textures/hud/zoom_custom_scope`. A shader at
that name may point to any image. If the shader is absent or fails to load,
the standard zoom artwork is used. This uses the existing item name in
`CS_WEAPONS`, so it does not change the network protocol.
