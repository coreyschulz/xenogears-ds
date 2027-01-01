# On a Linux handheld with two screens

The port can take two displays to itself on a Linux without a desktop. It has been tried on one device, an Anbernic RG DS Plus (RK3566, Mali-G52, two displays of 1024 x 768) under BananaOS. There is no download: what follows is for building it yourself.

| Variable of the environment | What it does |
|---|---|
| `XDS_DISPLAY` | A part of the name of the display for the game, such as `DSI-2`. The program then has the two screens to itself: no windows, no message boxes, no folder dialogs |
| `XDS_SECOND_DISPLAY` | The same for the second screen, such as `DSI-1` |
| `XDS_GAME_RATE=1` | One picture for each frame of the game and none in between, for a slow GPU. It works without the other two |

The names of the displays are in the log. SDL needs `SDL_VIDEO_DRIVER=kmsdrm`, and a Vulkan driver that can show pictures without a desktop (`VK_KHR_display`).
