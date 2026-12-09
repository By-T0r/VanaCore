# Changelog

What's new in each VanaCore release. A release's notes on GitHub are its section here (`## 0.9.46

### Changed
- Indoor lighting: a Mog House takes Indoor lighting one step darker than the setting (to -1 at the least), as it stood far brighter than a cave or a city's rooms at the same setting, lit whole by the game's point light and its lamp light. The lamps' light now falls off on what is turned away from them (down to almost none, eased a little past side-on), where it kept 0.35 and a character's far side stood lit as its front; and it lifts dark surfaces less (0.2th power of their brightness, the 0.4th lifted every dark thing to one flat haze) with less of the lamp's own colour washed over everything in reach (0.01, was 0.06). indoor_light is one value now (g_gfx_indoor_light), its two ways worked out where used (d3d8_sun.c indoor_level, d3d8_indoor_bright) (d3d8_sun.c, d3d8_sun.h, d3d8_night.h, gfx.h, gfx_dispatch.c, gfx_d3d12.c, gfx_d3d12_lamp_hlsl.h)
- Indoor & Dungeon Lighting: the lamp lights' layer is no larger than half the screen each way, as well as half the scene. It was half the scene alone, and the scene is 3072x3072 by default, so at 1920x1080 the layer (1536x1536) had more texels than the screen, each with up to 36 lights, the characters' shadow maps and 4 traced rays: a laptop's GPU went from 60-70% to 80-100% at Port Windurst (reported 2026-12-08). fx_lampb blurs it in 4 x 4 blocks, and ll_px and fx_elc read it at any size (gfx_d3d12.c)

### Fixed
- /vana stats is a small window: the frame's time, FPS and GPU time, the PC's and the card's readings, Record Stats Report, Pause and 5s average, in one narrow column. The breakdown of where a frame's time goes (the bars, the tree, the sampled game code) is in the report it writes and /vana stats save, no longer in the window; a size kept in config\imgui.ini from the wide window is held to the narrow one's most (stats.cpp, reference.md)
- Stone Relief keeps the game's Bump Mapping off: with Stone Relief on, Bump Mapping is turned off whatever [graphics] bump or the game's own option says, and /vana shows its switch off and locked (its Toggles chip says why). With Bump Mapping on, the bump shaders draw the zone's ground, and Stone Relief lays its paving by world position only on the fixed-function ground (d3d8_kerb.h uvw_begin), so its stones followed the game's own coordinates, turned and shifted piece by piece (reported in Lower Jeuno, 2026-12-09). data.lua's read() takes a row's off_if (kept off by another setting: shown off) (graphics.cpp, data.lua, reference.md)

## 0.9.45

### Changed
- VanaCore App 0.1.13
- PlayOnline ends with the game: once FINAL FANTASY XI has closed (FFXiMain.dll gone), however it closed, pol.exe ends too, with addons and plugins unloaded first. Before, it ended only when the game's teardown faulted, so a game closed cleanly (/shutdown too) went back to PlayOnline's screens, one to close by hand per client (polviewer.cpp, polviewer.hpp, reference.md)
- VanaCore App AUTO START: the next profile is started 2 s after the one before has its pol.exe running (or its VanaCore.exe has ended), each logging in by itself meanwhile, in place of waiting for each one's login; the login file (%TEMP%\VanaCore\vanacore.<pid>.login) is gone. reference.md: [camera] view.fresh, retail.slot and the XIUI+ notes brought up to date (home_autostart.cpp, home.h, app README.md, pollogin.cpp, pollogin.hpp, settings.cpp, reference.md)
- XIUI+ "Keep menus above chat": a window VanaCore puts over XIUI+'s chat is put where XIUI+ would lift it. XIUI+ lifts a menu its chat covers every frame from wherever it was put, so the Action Menu went there and back each frame, a frame at VanaCore's place when it opened (reported 2026-12-08). xiuiplus::chat_lift reads XIUI+'s settings for how far it would lift a window; hudwin's windows (not its HUD's: party, alliance, gauges, help, Menu Content's box) and the custom menus are put that much higher (xiuiplus.cpp, xiuiplus.hpp, hudwin.cpp, macrobar.cpp, chat.cpp)
- Water: a ripple layer that grows as it's drawn stays the game's. The ripples spreading from a waterfall's foot (Jugner Forest's pool, 2026-12-08) are blended layers whose world matrix scales x and z and grows; made VanaCore's water they came out as an opaque foamed sheet, only on the frames their box missed the floor, and the pool flipped between the two looks. A layer drawn off a yalm's scale stays the game's while it grows, or till it has been drawn 30 times at its first scale (water_stretched, d3d8_water.h)
- Settling snow: none on the game's water, nor on the bed seen through it. A stream drawn as the game's water layers over a bed painted as water had the snow lying on the bed, white from bank to bank (Jugner Forest, 2026-12-08). While the snow lies, the game's water draws (GfxDraw game_water) mark the stencil (WATER_STENCIL) and the characters' mask, now R8G8, takes them into its green (cmask_pass, wmask_usable); the coat, its lip and the prints lie on none of it (gfx.h, d3d8.c, gfx_d3d12.c, gfx_d3d12_cmask.h, gfx_d3d12_snow_hlsl.h, gfx_d3d12_snowprints_hlsl.h)
- PlayOnline login: no mouse from the member list on, and AUTO START waits for each login. A hand moved over PlayOnline while VanaCore logged it in picked another member or button, and the keys after went to the wrong place: from the member list on its DirectInput mouse reads nothing (input::frame_press, as while the game window's frame is pressed) and its window's mouse messages are dropped till the login's over, and its first key is a cursor key, which brings the keyboard's cursor back from mouse mode. %TEMP%\VanaCore\vanacore.<pid>.login says "working" from the start and "done" once the login's over, however it ended (settings.cpp's sweep takes a gone process's out with its ini). VanaCore App's AUTO START starts the next profile a second after the one before is done with (its login file says done, its PlayOnline has gone, or it has no login to do: 5 s after its pol.exe came up with no file), where it went 3 s after the pol.exe came up, so no PlayOnline comes up over another one's login; its bar says "Logging in" meanwhile (pollogin.cpp, pollogin.hpp, input.hpp, settings.cpp, home.h, home_autostart.cpp, app README.md, reference.md)
- listtext.cpp: Clip's index and alone start at 0 and false where they're declared, as its limit does (listtext.cpp)
- /vana: the menus' font is Game Options > Menus > Menu Font Style. Its True Font line (menu.font: the Magic and Abilities lists, Config, the job and skill menus, quests, Search, Linkshell, the Mog House, the macros' names), True Font's General until now, is the Menus page's first section, as Inventory has the item lists' (asked for in game: "make that its own option, and move it to Menus"), its shadow under it; General is off the True Font page. Its switch still sets the areas following it while unset to what they are first, so they stay as they were (MENU_FOLLOWERS, area_switch's `pinned` a list of keys too), and the areas that follow it say Menus > Menu Font Style in their tips. Nothing in vanacore.ini moved (data.lua)
- True Font: the soft shadow (<area>.font.shadow) under every text drawn whole. Since the menus' and lists' text became whole texts (2026-12-05), a shadow switched on for General (menu.font), Menu Lists (lists.font) or the chat did nothing: the letters laid one by one had it in their outlines' picture (chatfont_wide.h add_glyph), the whole texts never drew one, and only the main menu's and the Config windows' labels got it (labeltext.cpp, 2026-12-08). Reported in game: the Magic list (General's text) showed no shadow with it on. Now each text drawn whole has its area's shadow under it, made once by chatfont::shadow_picture and kept while it's drawn (textshade.hpp): the menus', Menu Lists' and the chat's rows, the item lists' names, the party and alliance lists' names and numbers and the Equipment window's slot names (listtext.cpp), the macro bar's names and keys (macrotext.cpp), the chat log's tabs (chattabs.cpp), the Status window's and the Target window's names. Every text's shadow is drawn before any text's letters, so a row's shadow is never over the row above it, as the letters laid one by one draw every outline before any letter. The chat input line, one picture, has the shadow with its outline's stroke over it in the outline's place, as the letters laid one by one have it (shadow_picture's `edge`); it had its outline at full strength and no shadow with input.font.shadow on (chatline.cpp, chattabs.cpp, listtext.cpp, macrotext.cpp, statuswindow_name.h, targetwin_name.h, chatfont_whole.h, chatfont.hpp, textshade.hpp)
- Stone Relief: the kerbs are the zone's ground, not a character. VanaCore's kerbs are drawn with DrawPrimitiveUP under the identity, as the characters are, so d3d8.c is_character took them for one: they wrote the characters' stencil bit, and the world drawn over them after (the kerbs go out with the frame's first paving) left it there, so a balcony or a wall in front of a kerb took a character's snow, occlusion and reflections in the kerb's shape (a "reflection of the kerb" seen through the world in San d'Oria, Whitegate and Port Bastok, 2026-12-08); and the kerbs were lit by characters.brightness, brighter than the paving beside them. A draw while the kerbs are drawn (kerb_drawing) is never a character's (d3d8.c, d3d8_kerb.h)
- VanaCore App 0.1.12
- VanaCore App: AUTO START starts every profile with Auto Start switched on. A profile's Auto Start switch on the Profiles tab puts its settings file in the App's [app.autostart] (<n>=<file>), and AUTO START (orange, beside START when Retail is picked) starts each of them as START does, VanaCore.exe --retail --ini <its file>, each a PlayOnline of its own that logs in to the profile's PlayOnline slot ([client] retail.slot): one after another, the next once the one before has its pol.exe running (or its VanaCore.exe has ended, or 3 minutes have passed) and 3 seconds after that, so each one's administrator prompt and PlayOnline come up on their own. The App shuts after the last, or shows on its Errors tab which didn't start. The button is Play's face in orange (ui.cpp Button::Orange) (home_autostart.cpp, home.cpp, home.h, home_profiles.cpp, home_servers.cpp, ui.cpp, ui.h, VanaCoreApp.Dll.vcxproj, app/README.md, reference.md)
- Character creation on a Mac (issue 35): Direct3D 11 says which shaders it refused, and Freeze watch watches from the game's first frame. On renderer=d3d11 a shader the HLSL compiler made that the driver, or a layer that translates Direct3D 11 (DXMT under CrossOver), wouldn't take had its draws left out for good with nothing in the log, where Direct3D 12 logs its failed pipelines: the first 8 refusals are logged with the error, the shader's size and what it draws (pre-transformed, lit, its stages), and the draws left out for shaders that couldn't be made are counted, said 10 seconds on and then a minute apart, 10 times a session. Freeze watch, armed until now by the first zone-in, is armed by the game's first frame, so a freeze in the title, the lobby or character creation leaves every thread's stack in the log; its line says when there's been no zone-in. vana.gameui.press and gameui.on had up and down, and left and right, the wrong way round ('up' moved a menu's cursor down): the game's numbers are 2 up, 1 down, 3 left, 4 right (FFXiMain's key mapping at 0x101A9F80, a row's links at 0x1011AE20), and plugin_api.h's VANACORE_EVENT_* with them (gfx_d3d11.c, freezewatch.cpp, vana.lua, plugin_api.h, reference.md)

### Fixed
- Camera: [camera] view.fresh (on by default) draws each frame with the camera as it is that frame. The game builds its view after the frame is shown, so every frame was drawn with the frame before's camera: a frame's lag on turning, and above 60 FPS the character and its name jumped against the world on the long frames. The camera's update for your character (third and first person) builds the view again once it has moved the camera (camera_view.h view_follow, view_first, view_frame; from xi-on-anything's frame_view) (camera.cpp, camera_view.h)
- Settling snow on trees: a branch's snow no longer comes and goes with the camera. The smooth normals are turned to the side of the face the camera sees, so a drooping fir branch (a two-sided card cut out by its alpha) faced up from above and down from below, and its snow went as the camera crossed its plane (Jugner Forest, 2026-12-08). vn_replay marks a caster that is alpha-tested and drawn from both sides (D3DCULL_NONE: leaves, branch cards, grates) through sun_f.w, and emit_fs_tail stores its normal two longer (four or five times; smooth_at still tells lit from baked); snow_lies2 lays the snow on such a pixel by its face to the sky, without the depth's slope (the face the camera sees, and none through the gaps in the leaves) and without a lip (gfx_d3d12.c, gfx_hlsl.c, gfx_d3d12_snow_hlsl.h)
- Retail "can't dismount": an alias whose command runs its own trigger doesn't run again for a line an addon hands the game. Windower's alias dismount all /dismount, brought over, is /alias /dismount /all /dismount (/all: /send @all), and Send's input /dismount, here and on every character it reached, ran the alias again, round for ever: nobody got off their mount. A line an addon or plugin hands the game on its own account (Windower's input and windower.chat.input, Ashita's QueueCommand, a Windower plugin's SendCommand input) carries chat::kFromAddon, and for it a /<trigger> line (one slash) of an alias whose command, its aliases expanded, runs that trigger isn't expanded: it's the game's command, as in Windower (aliases::expand, runs_itself; logged once an alias). Typed, a macro's, a menu's or a bind's still runs the alias, and //dismount always does. vana.chat.run takes it as its third argument (from_addon). VanaCore App's From Windower: init.txt's // lines are Windower's comments and stay comments; until now their slashes were taken off and they ran ("/Addons not loaded through the launcher" opened /addons at every start, a // lua load taken out was loaded), and at its start the App makes those lines in each boot script's From Windower part the comments they were (migrate::fix_windower_comments, the script kept first as <name>.txt.before-comments). Windower's addons\libs that VanaCore doesn't carry (HealBot's lor\) are copied to addons\windower\libs, LuaSec's ssl left behind (aliases.cpp, aliases.hpp, chat.cpp, chat.hpp, chat_raw.h, lua_api.cpp, ashita\core.cpp, windower\objects.cpp, ashita.lua, windower.lua, migrate.cpp, migrate.h, home.cpp, home_addons.cpp, app README.md, reference.md, 05-chat-and-commands.md, 13-ashita-and-windower.md, 15-api-reference.md)
- Rain and snow: a house's or a shop's rooms shelter them. A town's houses and shops are sub-areas, their rooms drawn from a DAT of their own in place of the building's closed shell, which is all the zone's DAT has: a back room of a San d'Oria house the shell has no roof over had the snow falling and lying in it (2026-12-08). The zone's sub-areas are read from its DAT's ZoneInteraction section (zonemesh::sub_areas, its 'm' volumes), the one the game shows from its zone renderer's +0x17C (zone_casters.cpp shown_sub_area), and that one's DAT read on a thread, its meshes' solid parts handed to the graphics layer (vanacore_gfx_set_sub_area_mesh) as a third source of the shelter's roofs, binned apart from the zone's so a house entered doesn't bin the whole zone again (d3d8_rain.h CoverBins). A sub-area's roof, and the zone's with one under it, is laid 1.6 yalms higher (COVER_INDOORS), so the rafters just under a ceiling take no snow either (zone_casters.cpp, zone_casters.hpp, zonemesh.cpp, zonemesh.hpp, d3d8_rain.h, d3d8.h, native.c, vanacore_gfx.h)
- Sun shadows: doors and lifts cast with a blended piece in view. The pass that draws a slot's doors and lifts for the sun's shadows drew where the slot's last pieces left the draw states, often blended (glass, a glow), and DrawUASSubchunk sets a part's blend but never its depth write: a door's parts came out not writing depth, which isn't a caster (d3d8_casters.h seek_world), so every door cast nothing whenever the camera had such a piece in view (Southern San d'Oria, 2026-12-08: the sun through a shut door once it had opened). The pass puts the opaque states back first, as the game does after its walk (opaque_states: ALPHABLENDENABLE 0, ZWRITEENABLE 1 and the opaque ZBIAS, while the renderer's note says the last part was blended; kSlotEnd made longer for the device's and the ZBIAS's globals), and the doors' and lifts' log line is said once of its own, apart from the whole pass's (casters.cpp)
- Camera: zooming beside a wall no longer shakes the camera in and out. The zoom moved the camera along its line by the zoom's own ratio from wherever the game's wall ray had left it, nearer than the zoom: each frame the game's ray took it back in, or lock's ease out to the wall, while the zoom moved (zooming in, logged in by a wall, 2026-12-08). Held nearer than the zoom by a wall, the camera now isn't moved in till the zoom's nearer than it, nor out past the wall: wall_room, the game's ray along the camera as drawn that lock's ease had to itself, now kept for both (camera.cpp, camera_walls.h)
- True Font: a chat row the game's clip hides isn't drawn. The game draws rows its clip hides (the one over a chat window's top row, a row sliding in, the room kept for the chat line while a menu is up), its letters standing in their 16 x 16 cells where True Font's reach past them (descenders, a larger font): a row hidden that way showed its letters' bottoms, specks over the top row of an NPC's lines (reported 2026-12-08). A chat row's letters keep the clip the game draws them in (vanacore_gfx_clip_now, its viewport) and the row is drawn whole only where the game shows it: not at all with its baseline over the clip's top, its cells' top rows under its bottom, or its cells all covered; cut at the clip's top or bottom where its cells cross it, its soft shadow too (listtext.cpp row_limit); inside the clip it's cut by its window, as before (chattext.cpp, listtext.cpp, listtext.hpp, d3d8_chatfont.h, d3d8.h, native.c, vanacore_gfx.h)

## 0.9.44

### New
- Retail: pollogin.cpp's Spot members have initializers (cppcheck's uninitMemberVarNoCtor, new since the auto-login commit)
- Retail: PlayOnline logs in for you. [client] retail.slot=<n> (1 to 20, set per profile in VanaCore App's Profiles tab, PlayOnline slot) picks the n-th member of PlayOnline's member list once a start, opens it and presses Log In as the keyboard would, and at the password prompt connects with the slot's password from Windows Credential Manager (VanaCore/PlayOnline/slot <n>, saved by the App, never in a settings file), as Connect does. A One-Time Password account has the password typed on the prompt's keyboard and is left at the One-Time Password for the player; no password saved, PlayOnline asks as usual; anything not found as expected leaves PlayOnline as it is, with a log line, and is never tried twice in a start. app.dll's wait for its next frame now runs the MCP server's tools too, so the lua tool works in PlayOnline's own screens before FINAL FANTASY XI draws. VanaCore App's Profiles tab has a Duplicate button on each Retail profile: a new profile, "<name> copy", with a copy of its settings file, under it (pollogin.cpp, polviewer.cpp, mcp.cpp, home_servers.cpp, home_pages.cpp, home.h, home.cpp, reference.md)

### Changed
- VanaCore App 0.1.11
- /keybinds: the key binds window is drawn as /vana, Free camera and API Explorer are, from vana\draw.lua's pieces: its search box, switches, segments, drop-downs, keycaps and banners, and the Edit, Copy and Remove icons on the row under the mouse. As big as the /vana window times [keybinds] scale (a percent, default 100), resized from its bottom right corner (keybinds.lua, reference.md)
- Console: its top bar shows its icon and "Console" only, the "/console" beside the title gone (console.cpp)
- Camera: every game's zoom starts 8 out (within distance.min and distance.max), not half way to distance.max (camera.cpp kStart, data.lua's tip, reference.md)

### Fixed
- Effects: the light from the effects is drawn from batches. Each of the game's additive draws after the scene's effects was drawn again, as it came, into that light's target and its parts (lanterns, dimmed effects, character effects, the DLSS 5 skip): two target switches and a full re-encode per draw. A boss's pulse added some 700 of those draws a frame (a player's stats, 2026-12-07: 23 fps from 50, the GPU's time after the effects 0.8 to 5.6 ms, the draws' encoding 4.4 to 8.9 ms). The redraws are now kept with the moving things' (mo_keep) and drawn together with their target bound once (mo_flush), before the light is read and whenever their target or depth is cleared or turned off. A redraw that writes depth or stencil, or a character's, is still drawn at once. The batch code moved from gfx_d3d12.c to gfx_d3d12_mobatch.h (tools\lint filelen) (gfx_d3d12.c, gfx_d3d12_mobatch.h, VanaCore.Gfx.vcxproj)
- Ashita plugins: XIUI+ (issue 33) is split into its own elements in the HUD Manager's Addon View and Addons > Layout, as its own editor (/xiuiplus edit) has them: its party list, chat, player bar, experience bar, action bars, minimap, zone name, world info and the rest are each a window of their own, moved and scaled on its own, where before all of XIUI+ was one box over the whole screen. Where each is comes from XIUI+'s layout ([layout.<id>] in config\XIUIplus\settings.ini, read again off the game thread when XIUI+ saves it, scaled from its [layout.viewport]); an element XIUI+ has switched off (enabled=0, or a notifications group past its group_count) is left out, its place never drawn. Each of XIUI+'s draws goes with the element whose place holds half or more of it: the one whose place it covers half of (an element's own background), else the one holding the most of it (the experience bar, not the player bar's place over it), the element drawn before and then the best fit on a tie; else one whose last frame's box it's within 24 px of (a party list grown past its saved size); XIUI+'s own editor windows take none. Its mouse finds an element where it's drawn: the plugin's ScreenToClient answers through the moved boxes. XIUI+'s page in the HUD Manager has an Open XIUI+ Editor button, which closes the HUD Manager and runs /xiuiplus edit. In the HUD Manager an addon window's X, Y and Scale are on one line from its name's left, each value under its track and Scale without its reset (1.00x is its default), and rows no longer light up under the mouse (xiuiplus.cpp, plugin_move.cpp, fonts.cpp, d3d8.c, graphics.cpp, ashita and windower host.cpp, vana.lua, hud.lua, draw.lua, reference.md)
- True Font: the main menu's labels are drawn whole in mainmenu.font, as the Config windows' are: each label one text of VanaCore's own, where before the game's letters were kept and True Font's laid in their place one at a time, so the same letter came out a pixel different from one label to the next ("Bazaar" not quite like the rest, 2026-12-08). A label the game squeezes to fit its button ("Communication", "Alter Ego Points") is taken too while mainmenu.font.fixed is on (unset), drawn at the font's full size, its gaps of 2 units spaces; 0 leaves it to the letters laid one by one, narrowed as before. The labels drawn whole, the Config windows' too, now have their area's soft shadow (<area>.font.shadow), are drawn at their window's scale (<id>.scale, mainmenu.scale) about its point and sized for the layer ([ffxi] resolution.ui), and are cut where a window drawn after their own covers them, as the item lists' names are (labeltext.cpp, chatfont_whole.h, chatfont.cpp, textcache.hpp, listtext.cpp, vanacore.example.ini)
- Effects: the heat haze of a song on a whole party (Valor Minuet) no longer blazes with colour round the party some 1 to 2 seconds in (a player's report, 2026-12-08). Each screen-grab particle is drawn from the one copy of the scene with the game's own blend, dst = a * G' + (1 - a) * dst, in one draw; the two draws that added and took off a * (G' - B') summed over every haze on a pixel with nothing to hold it to one. [graphics] effects.grab documented (d3d8_grab.h, reference.md)
- Ashita plugins: XIUI+ works under VanaCore (issue 33). Its chat bar typed only the last letter: a plugin's key callbacks are now asked as the game's loop takes the key's message from the queue, before the game acts on it or TranslateMessage makes its character, as Ashita's keyboard hook asks them (plugins::take_key in input.cpp's PeekMessageA hook). IKeyboard::SetBlockInput and IMouse::SetBlockInput work, one switch each for every plugin, as in Ashita.dll: the keyboard's DirectInput reads empty (releases kept) and key presses' messages kept from the game, the mouse's messages kept after the callbacks; both let go when a plugin crashes. Ashita's offsets table (ashita.offsets.ini, [chat.inputtext] and the rest) is there from the start. The game's draw calls raise Direct3DDrawPrimitive and the other three (overlay.cpp; the first plugin to return true skips the draw), which XIUI+ reads the world's camera in for its bubbles and target rings. GetDeviceData callbacks get the read's flags then its room, in Ashita's order. A plugin's ScreenToClient, ClientToScreen and GetClientRect answer in the game's pixels, so XIUI+'s cursor and clicks line up in a window that isn't the game's size (window::plugin_pixels). While XIUI+ is loaded the game's chat logs are kept closed, so a new line no longer opens them over its chat. Get/SetWindowsKeyEnabled, Get/SetSilentBinds and Get/SetDisableGamepad set keyboard.windowskeyenabled, keyboard.silentbinds and gamepad.disable for the session (ashita core.cpp and host.cpp, plugins.cpp, input.cpp, window.cpp, overlay.cpp, binds.cpp, chat.cpp, gamepad.cpp, lua_api.cpp, windower host.cpp, reference.md, ashita-windower-compat.md, ffximain-offsets.md, addons 07-game-interface.md)
- VanaCore App: installing VanaCore or a bundled addon shows a bar sliding along (a marquee) instead of a full bar that seems stuck, from the download's end, its installer's signature check included, to the install's. The marquee is drawn again every 16 ms while it's up (ui.cpp Canvas::marquee, home_update.cpp, home_bundled.cpp, home.h kShareBusy, home.cpp's kMarqueeTimer)
- Hide UI: Balloon's balloon shows again with its Always on top on, in NPC talks and cutscenes (a player's report, 2026-12-08: it closed as soon as it opened). The Ashita port's Always on top draws it as an ImGui window, and its cinematic mode hides the game's interface 0.5 s into an event by writing the menu manager's hide mode (+0xB4) itself; every ImGui window went whenever that byte was 1, whoever set it. OnPhaseCtrl's three SetHideMode calls (the game's own key, Escape, a cutscene's reset) now go through VanaCore, which notes the mode as F11 does, and ImGui windows go with the interface only when the player hid it (hideui::hidden_by_player). An addon that writes the mode itself leaves them up, as Ashita does; fonts, primitives and labels still go with any hide (hideui.cpp, gui.cpp, reference.md)
- Targeting: Tab no longer freezes the game for good next to two characters on the same spot (issue 34). Tab past the last target walks back to the far end one target at a time (FUN_101579F0), each step strictly farther across the screen; the target it stands on is kept as a float while the others are measured at the x87 unit's precision, so above single precision (Direct3D 8's, which d3d8.c sets) two characters on one spot can each be farther than the other and the walk went back and forth between them for ever. The game's target checks running one after another for 250 ms in one frame now end it: no target till the next frame. The check is detoured for everyone, not only with drawdistance.target=game (distance.cpp endless_walk)

## 0.9.43

### Changed
- /vana: a page's icon in the list down the left has a space after it, as an addon's cube has; the bullet keeps its 10 (vana.lua M.hy.nav)
- /vana > Graphics > Toggles: the Mods page's switches are chips too: Rain, Wet ground, Wet characters, Lens drops, Weather, Settling snow, True Sky, Stone Relief, Sparkles, Zone lines, Zone name and Loading screen, each the same switch as its panel's. Stone Relief's chip stays off until its textures are downloaded, and says so (relief.lua M.relief_why, the folder looked at once a second at most); the Loading Screen's goes through its own switch (its addon and boot.txt line). Found in the Options tab's own rows, which merge_tabs now keeps by their old name (data.lua, relief.lua)
- Key binds: a symbol typed with Shift on US keys, as a bind's key name, is its key with Shift: ~ is Shift+` (a Windower init.txt's "bind ~ console", which Windower itself has no name for), ? Shift+/, ! Shift+1, and so on (binds.cpp, reference.md)
- Windower addons: coroutine.schedule(fn, seconds) returns the coroutine, as Windower's LuaCore does, not VanaCore's task table, so addons can hand it to coroutine.status ('suspended' while it waits: Skillchains, Balloon) and to coroutine.close, which takes it off the schedule and leaves its status as it was; fn may be a function or a coroutine of the addon's own, resumed in place (windower.lua, vana.lua, ashita-windower-compat.md, reference.md)
- /vana, the console and VanaCore's other windows: icons are centred by their ink, the middle of the glyph as drawn, not by their text box. The icon font's glyphs have 4 px of spacing after them and sit a little high in their line, so an icon was drawn 2 px left and high of the middle of its button (the close X in the corner of the box that takes its click); the gamepad tiles' hand nudges for it are gone (draw.lua M.ink and icon_centred, vanaui.cpp icon, vana.lua, gamepadtest.lua)
- Frame generation: VanaCore's weather particles (the snow, dust, leaves, embers, motes and ash of [graphics] weather) are drawn after the scene's effects while DLSS or FSR frame generation makes frames, held with the interface and laid over the upscaler's output, out of frame generation's hudless, so the made frames have them where the real frame does instead of moved with the ground behind them. weather_pass now only moves them on and lays the shelter map each scene; weather_draw draws them, flagged GfxDraw.fg_late (d3d8.c, d3d8_weather.h, gfx.h, gfx_d3d12.c, reference.md)

### Fixed
- /vana stats: VanaCore's world timed on its own, on the CPU and the GPU: True Sky, Mass Grass, Water, Rain, Weather, Settling snow, Snow Trails, Mass Birds, and the zone's floors and meshes drawn for the reflections and the sun's maps, each a line under VanaCore's world (under the game's scene on the GPU, the Direct3D calls on the CPU, Mass Grass with the squares of tufts it makes), and the composite's breakdown has the settling snow's coat. A tree button left of the close button folds the tree to its top rows (the frame, the GPU, the counters) and opens them again, with what was open under them as it was (gfx_work in gfx_dispatch.c round d3d8.c's scene end and sky.c's flush, gfx_d3d12_parts.h with the profile's names moved out of gfx_d3d12.c, gfx_d3d12_measure.h, stats.cpp, vanaui.cpp, reference.md)
- Discord: /vana > Client > VanaCore > Discord app picks the Discord application the profile shows as the game: VanaCore (VanaCore's own application, named "VanaCore - FFXI", with VanaCore's logo), CatsEyeXI, or Custom, a player's own application by its ID (Application ID, shown under it while Custom is picked: its digits, written on Enter or when the box is left; its art named "logo"). Kept as [discord] app and app.id. Without app it's VanaCore's for PlayOnline as installed (which had CatsEyeXI's application and logo till now, only named "VanaCore - FFXI"), else CatsEyeXI's; app=custom without an ID of 17 to 20 digits is the default. Another application picked clears the activity and connects to Discord again as it. /vana has a row of text typed in (kind 'text'), and vana.game.server() says retail. assets/discord_cover.png: the logo whole over the App's background at 16:9, for the Discord application's cover (discord.cpp, client.cpp, data.lua, vana.lua)
- Sun shadows: the sharp and middle maps take casters sunward as far as the far map's end, so with Range: Sharpness at Max a shadow no longer moves or changes shape as you walk back and forth, a lit square round your character where a tall caster sunward of its 200 units was clipped from its depth range (sun_fit's back, sun_cull; their still layers held to it: near_stale, still_stale's far end too). Softness is two rows, Softness: Environment (sun_soft) and Softness: Characters (sun_soft_movers, new: the shadows characters and anything else that moves cast, told apart by the maps' still layers, Direct3D 12), each Sharp 0, Low 0.025, Medium 0.08, High 0.16 (were 0.05, 0.1, 0.2). /vana Shadows: Sharp shadow range is Range: Sharpness, Middle shadow range Range: Sharp Blend, as five buttons; Shadow Quality under Distance; Underside Shadows in Advanced Settings; the buttons' padding 6 either side of each word, was 10 (gfx_d3d12.c, gfx_d3d11.c, gfx_sun_layers.h, gfx_d3d12_wet_hlsl.h, gfx_pom.h, graphics.cpp, data.lua, vana.lua, draw.lua, reference.md, d3d12-frame-order.html, vanacore.example.ini)
- Console: its kinds' pills (Errors, Warnings, Commands...) pick rather than toggle. With every kind shown, a click shows only that one; then a click on another adds it, on one shown takes it away, and taking away the last shows them all again (console.cpp, reference.md)
- Key binds window (/keybinds): while no bind takes screenshots, a Screenshot key button beside New bind binds Print Screen to /screenshot again. Where the start binds it so (VanaCore does, and Ashita's boot.txt SYSRQ line), it makes that bind now and takes scripts\keybinds.txt's lines for the key out, else it saves a /bind printscreen /screenshot line; Undo puts back what Print Screen ran before (keybinds.lua, reference.md)
- Windower plugins: the Nameplate plugin (Windower 3, 0x00040006) loads and runs. It calls the host's slots 0 and 3, which are Windower 4's settings block and console, slot for slot as Windower 4's PluginManager: left unknown, slot 0 took only `this` of its two arguments and Nameplate returned into its own block on the stack (an access violation in Load). Its settings file (plugins\settings\nameplate\defaults.ini), read and written through Windows' profile functions, is redirected with the plugins' other files (GetPrivateProfile*/WritePrivateProfile*, kernel32's and the api-ms-win-core-privateprofile sets). Nameplates: the Nameplate plugin is held off from the start, before scripts\boot.txt, when VanaCore will draw the names (True Font, or the shape or spacing fix), so a boot.txt line for it says why and doesn't load it, patching the game, only for the first frame to unload it; [graphics] nameplates* moved from graphics.cpp to graphics_names.h (legacy.cpp, abi.hpp, host.cpp, nameplates.cpp, nameplates.hpp, graphics.cpp, graphics_names.h, reference.md)

## 0.9.42

### Changed
- Camera: the mouse wheel zooms in every one of the game's mouse options (Config > Misc. 2: 0, 1 and 2), not just 0 and 2 (1d539e0). wheel_mode() answers true for any option once the game has its options, so the window procedure always hands the wheel to its reader (the menu under the pointer, else the camera) and both zooms read it (camera_wheelmode.h)

### Fixed
- VanaCore App: Settings > About > VanaCore version picks which VanaCore the App keeps installed: Auto (the newest), or any published release with an installer (0.9.10 on, from the Updates tab's list of GitHub's releases, now 100 long). A pick is kept as [app] vanacore.version in the App's vanacore.ini and its release's installer is run at once and at every start while the installed VanaCore isn't that version; the head says VERSION PICKED in place of UP TO DATE, and with the game running the App asks for it to be closed first. The App keeps its own two files when they're newer than the installer's, on Auto updates too. A zip install's drop-down is greyed out (home_update.cpp, home_settings.cpp, home_news.cpp, home_pages.cpp, home.cpp, README.md)

## 0.9.41

### Changed
- Camera: the mouse wheel zooms in the game's first mouse option (Config > Misc. 2, mode 0, which the keyboard size there also sets) as in its third (mode 2), with true zoom and the game's own zoom. The game checks the option ([[0x1062DACC]+0x44] == 2, FUN_1025C600) in two places on the wheel's way: the window procedure hands a WM_MOUSEWHEEL to the wheel's reader (the menu under the pointer, else the camera) only in mode 2, and to the mouse as a move otherwise (menus only), and the zoom reads the wheel only in mode 2. Both checks now call wheel_mode(), true for 0 and 2, and read_zoom asks the same; the option's other checks (which button walks, the left button's camera drag, the edge turn) stay the game's (camera_wheelmode.h)
- Sun shadows: Edge smoothing (sun_soft_zone) smooths only the zone's own shadows, never a character's or an effect's on Direct3D 12: on sloped ground under a low sun or moon it smeared a character's shadow half a unit each way, a blob past the legs (Selbina's beach at night). fx_blur tells a moving caster's shadow from the zone's by the sharp, middle or far map against the still layer it was made from: where the map is nearer the light than its layer, a mover cast it, and it's left sharp (gfx_sun_movers_hlsl.h movers, gfx_sun_layers.h blur_moving, sun_square). reference.md gains the sun_soft_zone row it lacked
- /vana debug: picking a view, a Shadow Layers part or a Normals view (or a rings Show/Hide button) always switches that pick on, taking out its [graphics.effects] <key>.enabled: a debug.enabled=0 left in vanacore.ini kept every debug view off whatever was picked, with no switch for it anywhere in /vana (debug.lua debug_pick)
- Window effects: [client] window.effects.speed (/vana > Game Options > Windows > Window effects speed, 1 to 25 times; the slider goes to 5) plays the game's own Window Effects faster, its Config option where a window's frame grows open before its contents show and shrinks as it closes: the length the game's Config setter writes (CatsEyeXI 0x1036A198, 25 ticks, about 0.4 s) kept shortened by it. With Window Effects off in the game's Config it changes nothing (windowfx.cpp)
- Free camera: /freecam turns with a drag of either mouse button, not only the right: the left drag that tilts the camera outside it did nothing once /freecam had the mouse. A release ends the turn once no button that started it is held (camera_flymouse.h, fly_look, fly_drag and fly_held moved out of camera.cpp)
- Windower: addons' keyboard event has the keys typed while the chat line is open, as Windower raises them (keyboard.blockbindsduringinput keeps them from Ashita addons only), a key a bind takes comes not blocked, as in Windower, and its flags have 8 Win, 16 Apps and 32 while the chat line is open: Trust's command list takes Ctrl + Up (36) as a Trust command is typed, and moves through its menus on the arrows it binds to block
- Sun shadows: the sharp map's fading edge into the one beyond it follows the player frame by frame on Direct3D 12: it went by the still layer the map is drawn through, which stays put while the map's cached casters are kept, so the hand-over jumped a unit or more at a time and shadows along it (a cliff's on Selbina's right) popped sharp and coarse as the player walked back and forth (gfx_d3d12.c sun_slice, u.smap3, smapn3, smapm3)
- Settling snow: Brightness (weather.snow.brightness, 0.5 to 1.5, 1 as made) sets how bright the settled snow is, never drawn darker than what it lies on, and Stone Relief pattern size (weather.snow.relief.scale, 0.25 to 4, 1 as made) how big the stretches of drifted stones and bare joints are on Stone Relief paving, larger the higher it goes (/vana > Mods > Weather; gfx_d3d12_snow_hlsl.h u.snowb)
- VanaCore App 0.1.10
- VanaCore App 0.1.9

### Fixed
- Sun shadows: the middle map is on by default again, out 60 units round the player (sun_mid; 0 since 2026-11-21), so a cliff a little way off has the middle map's 3 cm texels, not the far map's 7 to 15, with the sharp map kept at 10 for its centimetre ones. It's off from seven tenths of Reach (was nine), so the Medium preset's Reach 80 goes without its 128 MB. /vana > Graphics > Shadows: Sharp shadow range and Middle shadow range are out of Advanced Settings, under Distance, and pick Low, Medium, High or Max (sharp 10, 15, 20, 30; middle Off, 40, 50, 60, 80) in place of sliders: a sharp range under 10 did nothing on Direct3D 12, and a wide one spread its texels thin (data.lua, gfx_sun_mid.h)
- Sun shadows: doors and lifts cast again with the zone's own meshes (sun_zone_mesh, the default): the zone mesh leaves the map's door ('_') and lift ('@') pieces out, and the caster pass was off while it was held, so a shut door let the sunlight through (Neptune's Spire, Lower Jeuno, with the sun in line with the doorway). The pass now draws just those pieces within reach every walk, with the moving casters each frame, never kept and never in a still layer, so their shadows open, shut and ride with them (casters.cpp seek_movers, vanacore_gfx_seek_reach, GfxDraw.mover, Caster.mover, live_left_out)
- Camera: Stick slow-down time ([camera] stick.stop, 0 to 3 seconds; /vana > Options > Camera): once the controller's camera stick is let go, the camera goes on turning the way it was and slows smoothly to a stop; easing the stick back part way slows it the same way to the stick's new speed, and pushing it again takes over at once. 0 is the game's, a stop at once (camera_stick.h stick_glide)
- Graphics: a debug view /vana picks for the session isn't switched off by a [graphics.effects] <key>.enabled=0 in the settings file: a stray debug.enabled=0 left every debug view blank (graphics.cpp effect_enabled, ini::session_only)
- Rain and snow: a zone's drawn roofs are kept when its collision is read again mid-zone (Weather Effects or the rain switched on, the collision view, the ray-traced reflections), which dropped them till the next zone, and a cell of the shelter map inside a wall takes the roof beside it instead of the sky: the snow fell and lay in Lower Jeuno's halls, under its arcades and along their walls (d3d8_rain.h cover_fill)
- ImGui: a text size an addon gives with a font (AddText, GetFontBaked, CalcTextSizeA, CalcWordWrapPosition, RenderChar, RenderText) is held to 1 to 512 px, as ImGui::PushFont holds its own: partyfinder-vanacore 2.2.1's bell bounce (imgui.GetTime() less vana.time.clock()) asked a size in the hundreds of thousands every frame after a join request, filling the font atlas ("Out of texture memory") until the game crashed under Wine; the first one held is noted in the log (lua_imgui_methods.inc text_size)
- Camera: the game's own footprints (sand, snow, shallow water) are made again with the zoom out past 30 yalms: FFXiMain reads an actor's feet for them only within 30 yalms of the camera, which our zoom (distance.max over 30) took past; the reach is now measured from the point the camera looks at (camera.cpp reach_prints)
- VanaCore App: the server rail runs top to bottom again (darker, 68%), and the glass bar under the page is a panel floating like it, as wide, its corners rounded the same (Canvas::backdrop's glass_radius); an update's failed line sits inside the panel, the account and START moved up for it

## 0.9.40

### New
- HUD Manager: Windower addons' text and shapes in the Addon View and Addons > Layout (one "Text" window per addon, windower/<name>), moved and scaled like Ashita's fonts and primitives and kept in config\layout.json Windower addons' windower.text and windower.prim objects (vana.ui boxes) are added up per addon each frame and told to the layout as "Text and shapes##objects/windower/<name>", then drawn with its offset and scale. The addon's own positions are never changed: text:pos() and prim positions read what it set, and what it saves stays its own, the move on top. Its mouse events come in its own unmoved pixels (ui::to_own), so the texts library's hover and Shift + drag find its boxes where they're drawn.

### Changed
- VanaCore App: the settings gear is in the head beside the close X (a little bigger now), the glass bar runs the full width with the rail stopping on it, and Retail's Overview has PlayOnline's globe faint off its top right corner, cut to the page (assets/pol.png, res/pol.png)
- /vana: Client > Game split up. Its Display (renderer, mode, resolutions, frame rate, window, FPS counter) is Graphics > Display, the sub-tab Graphics opens at, with a monitor icon; Resizable window last under Anti-aliasing. Its switches are Game Options > Settings, with a cog under the HUD Manager. Keyboard hook thread and DEP at start are Client > VanaCore > Compatibility.
- Draw distance: an Objects slider ([graphics] drawdistance.objects) for how far trees, rocks and props are drawn, up to Scenery's; giant trees (trees.extend) left out where the camera can't see them; the occl settings documented
- LuaCore.dll: tested against Windower's own, call for call
- Windower: a LuaCore.dll of VanaCore's own, so an addon's own DLL finds Lua (#28)
- Launcher: retail's pol.exe made large address aware at Start Game (4 GB)
- Giant trees: cppcheck clean (the copy's floats through memcpy, Drawer's members initialized)
- Windower: get_mjob_data's blue magic from the first ask, by its slots
- Windower: get_position, get_map_data and get_item_augments, from the game's own code (#29)
- Windower addons: entering a Mog House is not a logout either
- Windower addons: a text in a font under 6 pixels or with a negative border, made only of spaces and full blocks, drawn as Windower draws it, as rectangles (Bars' bars and HP and TP marks, a green band across the screen before)
- Addons VanaCore has built in: timestamp held off while chat.timestamps is on; a once-a-session chat notice for addons and plugins whose job VanaCore does
- Windower addons: an addon's events are the ones it registers with windower.register_event (or a bare register_event), not another object's own (FindAll's texts tracker:register_event)
- Windower addons: string.gfind and math.mod, the Lua 5.1 names LuaJIT leaves out (Balloon: 'attempt to call field gfind')
- Screenshots: /screenshot hide keeps True Font's text, the game's own interface in another font
- Giant trees: the copy's matrix and corners written through memcpy, Drawer's members initialised (cppcheck)
- Sun disc: the sun drawn as a disc in the sky, with a haze, a horizon line and heat shimmer as it sets; off by default
- Retail: pol.exe marked large address aware at Start Game, so the game has 4 GB of memory in place of 2
- D3D12: Recompile shaders compiles them, not reads the same files back from the shader cache
- Window icon: VanaCore's from VanaCore.Core.dll itself, so retail's game window has it after PlayOnline
- Windower: get_mjob_data's blue magic from the first ask, by its slots
- Windower: get_position, get_map_data and get_item_augments, from the game's own code (#29)
- Windower binds and keyboard: Trust's menus (issue #26)
- Screenshots: a frame the 32-bit game has no memory for fails the shot instead of crashing the game

### Fixed
- Console (/console): a window of what addons and plugins say and the errors they raise, as Windower's console, colour coded by kind, filtered by addon or plugin, with a line to type commands in; GearSwap's errors in a user file are seen again
- Windower addons: text, shapes, the mouse and get_windower_settings in the game's pixels (its frame's, the back buffer's), as in Windower, scaled to VanaCore's interface and again when it changes; Chronicle's mouse no longer lands above where it drew (#28)
- Input: Disable left click character movement ([input] mouse.noleftwalk): a left drag over the world doesn't walk your character; the middle button's walk, in the game's third mouse mode, stays
- Windower addons: the load check stops after 0.25 s, and a name an addon only tests isn't reported missing
- Sun and its lens flare back in every zone: the game's 16x16 occlusion probes aren't held as grabs

### Misc
- Lint: two cppcheck findings over the baseline cleared: LuaCore.dll kept loaded on purpose (resourceLeak suppressed with the reason), Giant Trees' Tree members given initialisers

## 0.9.39

### New
- Chat line height: the chat line's row, the hold window's rows in the log and a new line's slide take the spacing

### Changed
- Chat log: how long a held line stays is a setting (chat.hold, the Hold time slider)
- Chat log: no gap under the last row while typing with the chat line moved (input.move)
- LockRect: no memory is E_OUTOFMEMORY, not D3D_OK with a null pointer
- Addons talking to each other: vana.addons.send and the addon_message, addon_loaded, addon_unloaded events (#25)
- Chat line height: the hold window's rows take the spacing too (chat.lineheight)
- True Font: the Chat Filters' "Hold" and "OFF" read as labels (menu2fon's letters)
- Windower: get_mob_by_id and get_mob_by_name look in C (Bars' 44 ms a frame in a busy town)
- PlayOnline: its desktop-wide mouse hook left out (retail.mouse)
- True Font: kanji in the menus' whole text keep their full width
- Background FPS: 30 by default (fps.background)

## 0.9.38

### Changed
- Chat timestamps: the wrapped lines' indent under the time taken out (chat.timestamps.indent)
- Title screen: snow over the title screen and the character select (title.snow)
- Giant trees: six-sided trunks to the sky with their branches, in-ground trunks too; off by default (trees.extend)
- Windower: SQLite is built in (Trust loads), and the chat line can be read and set
- Chat timestamps: the indent reads past the wrapper's 04 04 codes (chat.timestamps.indent)
- Plan: VanaSort and VanaFind (vana.sort and vana.find for addons)
- Giant trees: the trunk's band is cut from shader-drawn trees too (trees.extend)
- VanaCore App: Max FPS lists 120, 144, 165 and 240, as /vana does
- Windower: wc_match ignores case, as Windower's does (itemizer's "Unknown item")
- Windower: a plain coroutine.yield() carries on in the same frame (FindAll's delay)
- Giant trees go on up past where the zone cuts them off (trees.extend)
- Chat timestamps: wrapped lines can line up under their text (chat.timestamps.indent)
- True Font: the menus' and lists' text is whole text
- VanaCore App 0.1.8

### Fixed
- True Font: a list's rows scrolled above or below its window are cut by it again
- True Font: a list's letters outside their window's rectangle aren't cut by it (the title screen's terms)
- Login: a server key that isn't the login server's is a note, not a refusal

## 0.9.37

### New
- Windower: an added outgoing packet takes the buffer's own sequence number

### Changed
- Login: a server that takes only TLS 1.3 can be logged in to (Windows 11)
- True Font: the chat log's rows are whole text
- Hide your party's trusts (hide.owntrusts)
- Settling snow: Mass Grass lies low and white in it; patchy snow under trees

## 0.9.36

### Changed
- True Font: the party list's and the alliance lists' names and numbers are whole text
- /vana toggle <name> [on|off]: a Toggles chip from a bind or a macro
- Settling snow: a cloudy day's snow falls and lies outdoors only
- Discord: with several games open the Main is the one shown

## 0.9.35

### Changed
- Settling snow: snow falls wherever the snow lies
- Settling snow: snow found within 30 seconds of zoning in lies at once (was 10)
- Settling snow: DIAGNOSTIC log lines for why the snow comes, thaws or stays away
- Mass Birds: the name has a space
- /vana: the Mods tab's sections are in A-Z order
- MassBirds: Swarm chance is three buttons, Common, Normal and Rare
- Weather: Settling snow lies in the weathers ticked for it, and only in snow zones if asked
- Weather: Settling snow, with footprints and worn paths in it
- Al'Taieu: the dark pool under an Auroral Updraft drawn with the fog, whatever the draw order
- Height fog: the world's draws after the effects thicken below the camera only down to the fog's floor
- HUD Manager: Status Icons has no empty Timers heading
- Camera: Stick ramp-up time for the controller's camera stick
- Graphics: Characters shown at once (the game's 50-model limit) and a frame rate to hold in crowds
- True Font: a Japanese label's words laid in the whole label's box, so ユニティ情報 is its full size
- Addon packages: a .vcaddon installs Ashita and Windower plugins too
- MassBirds: flocks of the game's own gull cross the sky from time to time

## 0.9.34

### Changed
- Reflections: Reflect Effects draws the game's effects into its layer all at once (Eastern Adoulin's frame rate dip)
- VanaCore App: tells the game the profile it was started with and the install's version
- Windower: every windower.ffxi call checked field by field against LuaCore.dll, and the gaps closed

## 0.9.33

### Changed
- Windower: get_player() has target_locked
- Effects: a spell's heat haze is drawn from one copy of the scene (Valor Minuet's frame rate dip)
- Fog: the scene's ambient and fog are the pair most of its draws use, not the first draw's
- Reflections: the fake bump's four neighbour taps read the shadows' layer once, filtered
- Reflections: the ray traced layer's blur is two passes at the layer's size, not 81 taps a pixel in the lay-over
- Ashita plugins: a plain left click reaches their mouse callbacks (XIUI+'s windows and buttons)
- Discord: PlayOnline as installed shows as "VanaCore - FFXI"
- Windower: run(radian) runs along that heading (Silmaril's movement)

### Fixed
- Dark night: the game's Bump Mapping no longer leaves a zone's stone at full light

## 0.9.32

### Changed
- Login: the server key check is off unless [server] keycheck=1, and 2.1.1 is the version reported first

## 0.9.31

### New
- Windower addons: a packet an addon added goes out whatever another's handler returns

## 0.9.30

### Changed
- Free camera: /photo, and VanaCam's window where an install has it
- Shadows: Night time's rows apply with a placed sun or a held Time of Day too
- Player light: lit through the night whatever Night is; Darkness goes to 2
- Logs: a stats report opens Explorer only for the player; old logs deleted at start
- Stone Relief: a kerb stone on its own is left out
- Reflect Effects: trace the floors' rays at the effects' layer's size
- Multibox: each PlayOnline closes behind its own game

## 0.9.29

### Changed
- True Sky: only Ru'Aun Gardens is Sky, so Al'Taieu keeps its clouds overhead

## 0.9.28

### Changed
- Graphics: a float's finite test inline, not a call per shadow caster
- /fillmode alone switches between wireframe and solid
- Graphics: effects measured without a call per vertex, and only while the reflections mirror them
- True Sky: Hide upper clouds in Sky is on by default
- Addons: errors never unload a Windower addon, and are written without flooding the log or the chat log
- Windower: every bag has its 80 slots, before the game has sent them (GearSwap at login)
- Stats: the report's settings show each key's real default

## 0.9.27

### Changed
- True Sky: clouds below the camera in the Sky zones (#24)
- PlayOnline: polcore's own locks are each game's, not shared (multibox zone-in freeze)
- Stats: a timed recording's chat line reads "recording for X seconds. The final report will be saved to the logs folder."
- Reflections: Surface Depth in steps of 0.1, with finer low values
- VanaCore App: the Logs tab's header is just its buttons (no file count, no tooltip on Package Support Files)

### Fixed
- /vana: Fix Auto Run/Walk has a tooltip
- PlayOnline: credit Masikis for the multibox zone-in freeze fix

## 0.9.26

### Changed
- Windower: an input command keeps its trailing spaces (Shortcuts' mounts)

## 0.9.25

### Changed
- VanaCore App: Package Support Files on the Logs tab
- Lamp lights: shadows for the 16 characters the lights fall on most

### Fixed
- Sun rays: a plain bright sky no longer lays a blot over the skyline
- Camera: the zoom no longer writes over smooth timing's push-out (a crash)

## 0.9.24

### Changed
- Installer: an update leaves the desktop shortcut where the player put it
- VanaCore App: scroll bars can be dragged, thicker, and a 720 x 540 window
- FPS: above 60 the game keeps its normal speed, with TrueFPS's timing (#22)
- Frame pacing: steps aside for TrueFPS while it's loaded (#18)
- Windower: the 'party invite' event (#21)
- Stone Relief: a paving laid by the world on floor faces only, as an atlas's rectangle is: a .uv line for the whole texture laid a wall of the same texture in streaks straight down (Ru'Lude Gardens' brick walls under the stairs) (#16)
- Login: the current retail (Steam) client starts on a private server (#19)
- Windower: last_incoming keeps a packet an addon blocked (#23)
- Credits: Masikis for in-depth retail and Windower testing (#20)

## 0.9.23

### Changed
- Lighting: Indoor Light -0.5 by default, the lamps' light 2, its reach 20 and its shadows sharp
- Water: the game's own in La Theine Plateau and both Pashhow Marshlands
- Stone Relief: Reflection depth is 0.35 by default
- Freeze watch, and the process id on every log line
- Starlight Celebration: the decorations stand on the ground
- Input: a Windows key kept from Windows still reads as down to addons
- Aliases and scripts: several commands in a line, split by ;
- Stone Relief: Reflection depth
- Grass: grass is not cut away under a player who stands high up
- Lighting: Indoor Light one slider, real character shadows from the lamps
- Lighting: a Mog House is lit and shadowed by its own files

### Fixed
- Reflections: Windurst's dirt doesn't reflect

### Misc
- Lint: the indoor light's two new findings

## 0.9.22

### Changed
- Windower addons: a zone line is not a job change either
- Sound: sound.slots, and a watch over the loaded sound files
- Windower: get_bag_info's size is max, the name Windower gives it
- Grass: a Mog House has the city's zone id but not its ground
- Aliases: a trigger's slashes are not part of it
- Target window: the arrow over the target is not part of the window

## 0.9.21

### Changed
- Lighting: a lamp is a light the zone has, not a flame that was drawn
- PlayOnline: a second copy is stopped by its mutex, not its window
- Lighting: a spell's own glow is not taken for a lamp
- Lighting: the lamp and spell lights cast true soft shadows
- Launcher: the failure message boxes stay in front
- PlayOnline: several copies run side by side
- Windower: get_camera's aspect is the projection's, not the window's
- Lighting: characters cast shadows in a lamp's light
- Lighting: the Lamp Lights slider goes to 30
- Lighting: a spell light's shadow is stepped evenly instead of jittered
- Lighting: torches and lanterns light the world round them
- Input: the Windows keys are kept from Windows by DirectInput
- Windower: the rest of the API, from what its binary registers
- Lighting: a spell lights the world where it is cast
- Lighting: Dark interiors
- Windower addons: drop, lot, pass, widescan tracking, walk, the mob list and the camera
- Input: the Windows keys setting takes at once, with no restart
- Windower addons: a zone line is not a logout

### Misc
- Lint: the file-length baseline refreshed
- Docs: the Windower coverage tables regenerated

## 0.9.20

### Changed
- /vana: an addon's and a plugin's event rows keep their places
- /vana: the Normals view is the Debug window's, and never saved

## 0.9.19

### Changed
- Lighting: the Moon's Size and Brightness change the moon, not the sun
- Shadows: curved rock shaded by its smooth normals without shards
- /vana: a Time of Day bar under the header
- True Sky: slightly fewer high streaks
- /vana: Stone Relief's Textures a row with a state chip, in line with its banner
- Stone Relief: How deep slides smoothly, with finer low values
- True Sky: kept while an addon draws 3D as the scene begins (LibraPlates)
- Reflections: where a floor reflects comes from the zone's floors, not the picture
- Effects: the scene's camera from the zone when no character is in view
- True Sky: high streaks that curve and twirl, and a Cloud streaks slider
- Height fog: no sun glow from a sun behind the world
- Water: a surface over a bed of tiles is the water (Northern San d'Oria's moat)
- Reflections: off in Promyvion
- Draw distance: no far scenery past the lists from a list that holds none (Mount Zhayolm's tunnels)
- Scripts: lines in Windower's console form (jc war/nin, wait 2, input /x)

## 0.9.18

### Changed
- VanaCore App 0.1.7
- Addons: /vana is always on, and the key binds window can be switched off
- VanaCore App: installs VanaStore and keeps it up to date, and lists VanaCore's own addons first
- VanaCore App: the Updates tab shows the last four VanaCore and App releases

## 0.9.17

### Changed
- Stone Relief: reflections and shadows on its paving with the game's Bump Mapping on

## 0.9.16

### New
- Reflections' kept sky: a new zone starts with none, and what's kept follows the zone's fog

### Changed
- Reflections fade in over 10 seconds after a zone change

## 0.9.15

### Changed
- /vana stats <seconds>: a stats recording that stops by itself
- Stone Relief: its own normal maps, depth on by default and live (#15)
- VanaCore App 0.1.6
- Addon packets log: every packet an addon or plugin sends, under its name
- VanaCore App: a shorter welcome on Overview
- Direct3D 12: the rain's mask and the curved surfaces read behind a real branch
- VanaCore App: an Updates tab with the newest releases' notes
- True Sky clouds and water's sky copy, effects can be switched off from any renderer, fight watch for Absolute Virtue
- Login 2.2: PlayOnline's profile server through a relay, install checks and the region picked as xiloader does
- Retail: PlayOnline takes 20 accounts, goes straight to the game after login, and keeps its speed in the background
- Resizable window: on by default and under Resolution
- Fight watch removed: it took real screenshots at Al'Taieu zone-ins
- True Sky: VanaCore's own moving clouds in place of the sky pictures
- VanaCore App 0.1.5
- True Sky: sky pictures over VanaCore's sky ([graphics] sky=1, Direct3D 12, experimental), picked for the weather and the hour and crossfaded as they change
- [addons] boot= names the boot script in place of boot.txt (a file name under scripts\ ending .txt), so each of the VanaCore App's servers loads its own addons from the one addons folder
- VanaCore App: servers first. A rail down the left picks the server (Retail, then each private server, its icon or initials; + adds one; the gear is VanaCore's own Settings and Logs), and the tabs are that server's: Overview, Accounts (Retail: Profiles), Addons, Pivot, Graphics, Config
- VanaCore App: a Servers tab (Retail and private servers), and --loginversion for VanaCore.exe
- DLSS and FSR: Compare taken out
- Reflect Effects: no cover from effects that add light, nothing wide in the layer, a ray meets an effect only where it crosses it

### Fixed
- Windows key kept from Windows in any window mode, retail's hardware mouse on, Windower compat fixes
- GearSwap: job abilities and blue magic get their precast again
- Login: XI Loader's one-time passwords, menu, server key, hairpin fix and --diagnose
- Whitegate's gate floor: the sky's sheets don't end the world's scene, and the sun's glint goes whole into the maps' shadow

## 0.9.14

### Changed
- Notice banners: tighter text, lines 13 px apart (17 till now) and the title a line plus a 3 px margin above the text (16 px, 15 till now)
- Rain gloss: the sky's light never under a cool grey, so on a cloudy night (fog near black) walls and characters keep their gloss
- DLSS 5 on /vana where it can't run: the whole section locked with its switch shown off and a warning callout under the heading saying why (its rows stay in place, locked; none without Direct3D 12, where the DLSS panel's own bar says so); Graphics > DLSS > Logs: Open DLSS log (logs\dlss.log) and Open DLSS 5 log (DLSS 5's lines alone, out of the DLSS log and VanaCore's)
- Reflect Effects: leave out the sky's cloud domes and the zone's lit blended pieces
- Stone Relief: depth, kerbs and seamless paving from texture packs (#11)
- VanaCore App 0.1.4
- Rain gloss on walls and characters, camera zoom starts half way out, boot.follow, Windower addons get the login they missed
- VanaCore App: a Settings tab, FPS options and FFXI Config on Graphics, a welcome and Discord on FFXI, one button padding
- Characters: every character listed (Main, Alt 1..N), groups, and copies to any character
- Windower compat: windower.ffxi.move_item, stack_items and put_item
- VanaCore App 0.1.3
- VanaCore App: an Addons tab, From Ashita / From Windower bringing a player's addons, plugins and boot script over

### Fixed
- /freecam switches the freecam addon on when it isn't loaded: an install from before 0.8.276 has no boot.txt line for it, so the free camera came on without its window (Weather, Time, the sequencer). Loaded as /addon load does, so it's in boot.txt from then on
- VanaCore App: installs the latest VanaCore beside itself when VanaCore.exe isn't there, and 60 px taller

## 0.9.13

### Changed
- /vana > Effects: Brightness Bands under the colour grade's Advanced Settings
- Reflections: Hide Rain in Reflections (refl_no_rain, on by default)
- Reflections' effects traced through a layer of their own: no mirror, no floor levels
- Reflections' effects: mirror levels from level ground only, not a stair's ramp
- Reflections only on floors one can walk on (refl_walkable, on by default)
- Reflections: a stair caught by its collision's tilt from up too, not only from the picture's normal
- Ray-traced reflections: a character's reflection only where the screen's ray truly meets them
- Ray-traced reflections on stairs: no flicker over the steps, the railing's top or the effects
- Ray-traced reflections: a sky map, so the floor shows the sky above the picture too
- Ray-traced reflections: effects mirrored about two floor levels; the sky as the screen shows it
- VanaCore App 0.1.2

### Fixed
- Retail's 2026-11 client: the target read right again (YunaUI's target bar), and the gamepad's XInput check found in retail
- VanaCore App makes VanaCore's addon and plugin folders as it opens (addons\ashita, addons\windower, plugins\ashita, plugins\windower), each with its README, where they aren't there, as VanaCore does at start: the list and the writer are one header both build (src\core\folders_make.h; folders.cpp logs what it wrote)

### Misc
- tools\sigverify.py: what VanaCore reads from FFXiMain.dll checked to mean the same in other builds; tools\sigaudit.py committed

## 0.9.12

### New
- VanaCore App: VanaCore updated by itself as the app opens, where VanaCoreInstaller.exe put it (unins000.dat): the glass bar says Checking for updates in place of the profile and START, downloads a newer release's installer with a bar, checks its signature is this app's signer, runs it silently over the folder (the app's own exe and DLL moved aside to .old first, so it's never closed), then the profile and START come back with the new version. A green UP TO DATE pill beside the head's version when nothing's newer or it just updated; a failure gives START back with a red line. Only this install's own VanaCore in use holds it back. Tested on a retail install: 0.9.10 to 0.9.11

### Changed
- VanaCore App 0.1.1
- Ray-traced reflections from stairs and hills: the sky kept, effects on the floor in view, Whitegate textured
- /vana Reset: a panel's Reset leaves what each setting's own reset would
- VanaCore App: the HTTPS download and file checks shared (app\shared\net.cpp, net.h: WinHTTP, the system's proxy, TLS 1.2 and 1.3, WinTrust) by VanaCoreApp.exe's update of the DLL (exe\update.cpp) and the DLL's update of VanaCore from its home screen (dll\home_update.cpp). Not built or tested yet
- /vana: one layout, the one with the pages as tabs in a header. It was behind /vana3 and kept per person (layout = 'hybrid' in config\addons\vana\settings.lua), so players kept the old window, with the list of every page and the tools at the left, since 0.9.10. The old layout is gone: its title line, its list, its minimize and close; so are layout in settings.lua, /vana3 and /vana classic
- /vana Reset: an effect's strength back to its slider's default in the key's units (Reflections' Strength 5, not 10)

## 0.9.11

### Changed
- mcp 1.2: sym(name) and vcall(name, signature, ...): VanaCore.Core.dll's symbols from the .map beside the loaded DLL, refused unless the .map's timestamp is the loaded DLL's, at the base it's loaded at; C names with or without the leading _, C++ by a mangled name's start (one match only). An address carried over from another build called into some other function and took the game down
- Reflections: the bed under deep water takes none. floor_ok took the deep water's floor (kind 9, at its surface) over a river's drawn bed as collision hiding the floor, and the bed borrowed its neighbours' answer from a ring 8% of the screen across: from afar the ring reached the stone banks and the bed under East Sarutabaruta's river took their sky, milky water; zoomed in, none
- Water: a pond's flood stops at a fall. East Sarutabaruta's upper river flooded the river below its fall at its own height, 4-5 yalms over the game's water, and a 22,000-cell flood hung 8-13 yalms over the rivers north of it: the deep water's floor (terrain 9) counts only within FILL_SURFACE (1 yalm) under the level, a cell is made water from a neighbour only if its floor is no more than FILL_STEP (2.5) under the neighbour's, a flood's cell with a point over ground more than FILL_SHELF_DOWN (1.25) or another water's surface more than FILL_STEP under the level is none (the stair of water hanging beside the G-8 fall), shelves lie no deeper than FILL_SHELF_DOWN, and a flood's shelves reach FLOOD_SHELF (2) cells, not 8 (a bank's top a hand under the level chained water down it past the lip)
- /exec and /include: scripts in subfolders (/exec folder/script runs scripts\folder\script.txt), as Windower has them; each part checked, so no '..', drive or leading slash gets outside scripts\
- Ray-traced reflections: characters reflected from the feet up, not cut off at the knees
- Build Installer: AzureSignTool unquoted in Inno's sign command (pwsh passed the quotes to ISCC escaped: "Failed to execute Sign Tool command")

### Fixed
- Folders: addons\ashita, addons\windower, plugins\ashita and plugins\windower made at start if they aren't there, each with a README.txt saying what goes in it (written when the folder has none), so a new install shows where things go (folders.cpp; plugins.cpp no longer makes the plugin folders itself)
- Login: xiloader 3.0 (LandSandBoat from 2026-11-05), the lobby's data and view connections over TLS. VanaCore reports 3.0.0 first and, refused for another version it speaks (the server's message names it: "requires version 2.1.x"), logs in again once with that, the lobby plain: the version is checked before the password, so the refusal isn't a failed login. [server] loginversion= reports that version only. The data link is TLS end to end; the game's view connection goes to a relay on this machine (connect() redirected) that carries it to the server over TLS, as xiloader 3.0's does (loader_lobby.h). The launcher's Schannel client is shared (vanacore/tls.hpp: chunked writes, read what's there, no time limit after the handshake, the Windows 7 TLS 1.2 retry). The data link's packets are framed by their fixed sizes (5-byte requests, the 0x148 character list), as LandSandBoat writes them at 2.1 and since. GameLogin::lobby_tls, BootInfo 7

### Misc
- README: the Retail section's installer download is a button (assets/download_retail.png)

## 0.9.10

### New
- VanaCore App (app/): a C++ GUI in two signed files, VanaCoreApp.exe (the splash, the update check to come, then loads the DLL; changed rarely, as a new signed exe starts its reputation over) and VanaCoreApp.dll (the views and logic, updated freely), as the CatsEyeXI launcher's bootstrap and App.dll split. Its own solution (app/VanaCoreApp.sln, x86, the CRT linked in), a plain C interface between them with a version the exe checks (shared/app_api.h), each file's own version (shared/version.h), and the .vcaddon card's look (shared/ui.cpp). The first view: Play (VanaCore.exe --retail beside it) and Close
- /vana: Graphics pages tidied. Draw distance: the hide toggles sit with the distances, Fog is above the Advanced Settings box, no Distance or Hiding heading. Shadows: the day and night rows (Distance, Shadow Quality, Softness, Underside Shadows) at the top with no heading; Shadow Quality is Low, Medium, High, Max (512 to 4096; 8192 is an ini edit) and Softness is Sharp, Low, Medium, High (0, 0.05, 0.1, 0.2). Ambient occlusion, Reflections and Glow quality name their top level Max (Ultra gone: Max is the 24 taps, the 32-tap level is ini-only); AO's On characters is Characters Strength. Lighting: Ambient Light Strength, Sun Strength and Indoor Brightness are plain sliders at the top with no heading or switch (above 0 is on; M.unswitched switches on one an old <key>.enabled=0 left off), the two character light rows under them, and Temperature is Day/night warmth in Colour grade under Warmth. The Toggles page's chips for those follow the sliders (value off/on). The new layout's green headings have no reset arrow; Enable Advanced Graphics Settings is red. docs/reference.md and vanacore.example.ini follow
- Sound: 100 sound slots for everyone, and sound.max_sounds a cap changed while the game runs. The slots are made as the sound thread starts whatever the setting; max sounds stays what's asked for (the game's 12 or 20 as before, the slots past it unused) and soundslots::reload (overlay.cpp's settings reload) gives the game a new one at once: vana.config.set, or the file once taken up, logged as Sound: max sounds N. The max sounds check's forced 20 follows it, never under 20. Tested in game: 100 sounds at once; set to 20 live, 150 asked for over 30 frames peaked at 21; back to 100, 91. Docs: reference.md, ffximain-offsets.md (also kPosition, kStop), vanacore.example.ini

### Changed
- bundle_app.ps1: the App release in $appRelease, not $app: PowerShell's names ignore case, so $app was the [string] -App and the release became text (app.yaml prod: "has no VanaCoreApp-*.zip")
- /vana: the Client page opens at its VanaCore sub-tab at each game's start; the other pages still open at the sub-tab they were last on. vana 2.4
- HUD windows: [client] <id>.scale draws one of the game's windows bigger or smaller, 50 to 200 percent about its anchor point (the HUD Manager's Scale under Position; Party List and Main Menu so far, the menus the main menu opens in its place taking mainmenu.scale). The game lays the window out as ever: the renderer maps its screen-space draws by their viewport (d3d8_winscale.h, vanacore_gfx_window_scale, nested scales composed; ui_map_axis keeps the target's edge under a second mapping), and the mouse's tests of it are asked where the game laid it out (hudwin_scale.h: IsOnWindow's hook, IsOnButton through chat.cpp's on_button_hook); the HUD Manager's box is as big as the window is drawn. /vana: Frame rate's rows are above the window's place, and a section's sliders share a value column as wide as their widest value, so the tracks end together. In the docs and example ini
- Reflections: wetness is a look of its own: wet ground darker with its colour deeper and the reflection sharp from above, dry ground softer (more blur, ray-traced blur raised as refl_wet goes under half) and reflecting at low angles. With the ray-traced reflections' blur on, the floor's grooves are taken off after the blur (refl_relief), so Surface Depth still shows. The tree's ray keeps the first of two surfaces at one place (a triangle stored twice), which traded places ray to ray and flickered; the screen's nearer hit is shown only where the tree has no surface at that point. Render visual 33 shows what the tree's walk met (magenta out of steps, blue the sky). In the docs and example ini
- Screenshots without the interface: the MCP screenshot tool's ui false gives the 3D scene alone as the frame shows it (effects, upscaler, colour grade), copied just before the game draws its interface (gfx_scene_shot.h, d3d12 and d3d11). Water's triangles debug view ([graphics.effects] debug=34, d3d8_water_tris.h): each triangle a flat colour, its edges in black over it; on /vana's Debug view. Ray-traced reflections: the game's effects mirrored about a level raised by refl_rt_fx_level, a batch's pieces each a caster of its own, the ambient light and the sky's colour on what a ray finds. mo_draw's screen-fill tests moved to gfx_d3d12_mo_fill.h for gfx_d3d12.c's length; in the docs and example ini
- actorscale: a VanaCore addon that makes the target bigger or smaller, on your screen only (/scale: a window with a size slider; /scale <0.1-10>, up, down, reset, resetall, list)
- The log window's Maximum lines displayed (Config > Windows > Window Settings) goes down to 1, not 4 (game_config.cpp): option 15's least in its table, the Window Settings' Left key and the log window's own setter, which took anything under 4 as 24; in the docs
- Chat log: the expanded log's line selector in chat.lineheight's rows (chat_lineheight.h apply_selector): drawn and picked by the mouse by L pixels, not 16, and its box L tall from L - 1 over the row's bottom. With 20 px rows it stepped 16, fell between lines a few rows up and sat 5 px low, clipping the line's top
- A welcome line in the chat log once per game start, when the character is first in: [VanaCore] Thank you for using VanaCore! Type /vana in chat to get started (/vana in yellow)
- Ray-traced reflections on by default (refl_rt 2), worked out at a share of the scene's size (refl_rt_res, 0.5 by default; /vana Low to Max) with an optional Gaussian blur (refl_rt_blur) and the game's effects mirrored into them (refl_rt_fx), the tracing's shader and effects in gfx_d3d12_rt_hlsl.h and gfx_d3d12_rtfx.h. VanaCore's weathers other than rain (d3d8_weather.h, graphics_weather.h): embers, dust, leaves and wind, snow, motes of light and ash round the camera in the server's weather where the zone's files have it, none under shelter (weather, weather.fire/dust/wind/snow/light/dark, weather.preview for the session); on /vana and in the example ini and docs
- Chat log resized by chat.lineheight's rows (chat::line_height), not the game's 16 units: with 20 px rows a resized log kept 4 rows too few and left a gap over its first line
- Water: the whole sea (water.sea's plane over a zone whose water reaches its rim) drawn as a 24 x 24 grid (SEA_GRID), its cells finest round the camera, in place of one quad out to the reach (50,000 yalms with water.horizon): clipped to the view, that quad gave the pixels near the camera a surface place and depth a few centimetres off that moved with the camera, and in Bastok Markets' canal the shore's teal fade and foam rim came and went along the whole bank with every step
- Ray-traced reflections on /vana (Graphics > Reflections > Method: Screen Space or Ray Tracing, refl_rt 0 or 2; docs), the zone's own meshes traced with their textures and vertex colours. A True Font area's shadow switch is its own (only the buttons' chain, titles, main menu and Action Menu, shares one). gfx_d3d12.c and graphics.cpp over the filelen lint and gfx_scene_done over lizard's allowance (370 of 365) until they're split
- VanaCoreApp: Graphics has Mode, Resolution and UI resolution drop-downs as /vana lists them ([ffxi] mode, resolution.game, resolution.ui; a resolution pick takes out [window] lastsize), the scene effects switch and the renderers' notes gone. Profiles before Pivot; a Logs tab (every .txt and .csv under logs\ and chatlogs\, newest first, opened in Notepad); each profile a desktop shortcut "FFXI <name>" (VanaCore.exe --retail --ini, VanaCore's icon); the App's own tooltips on its icon buttons
- Ray-traced reflections, work in progress: a zone's blended parts and movers go into the zone mesh for the reflections alone (rt_only, their own buckets; blended parts as cut-outs by their texture's alpha, movers where they stand at the start), kept out of the sun's shadows. graphics.cpp and gfx_d3d12.c are still over the filelen lint's allowance (2492 of 2486, 17558 of 17454) until they're split
- Ray-traced reflections, work in progress (refl_rt): a bounding-volume tree of the zone's triangles (rtbvh.c) built from the zone mesh and walked in the pixel shader (the game is 32-bit: no DXR), the D3D12 side in gfx_d3d12_rt.h; with the zone mesh, floors and casters' changes it needs. graphics.cpp and gfx_d3d12.c are over the filelen lint's allowance (2492 of 2486, 17551 of 17454) until it's split
- True Font shadow on /vana: each area's Shadow on one line under its font line (a switch, Opacity a bar, Blur and Thickness drop-downs, what's drawn unset shown from the area it follows); blur up to 10, thickness up to 5, the shadow straight under the letters by default (x, y 0). Chat line height ([client] chat.lineheight, chat_lineheight.h: the chat draw's four row steps patched). Shadows' Time of day on /vana (freecam's daytime), freecam's panel on the shared tab bar
- VanaCoreApp: the home on the background picture (assets\appbg.png) under a dark tint, a frosted glass bar at the bottom with the status on the left (icon, title, detail, a bar for downloads) and START on the right: a drawn button, a drop shadow, a 1 px cyan border, blue left to right, PT Serif Bold (res\ptserif_bold.ttf, OFL) a pixel spaced over a dark shadow, white to a cool grey. Icons from Material Symbols Outlined (res\symbols.ttf, cut by res\make_symbols.py), loaded from memory. The head reads "v<VanaCore's version>  -  by: Vekien & Carver": VanaCore.Core.dll now carries a VERSIONINFO (ProductVersion from version.hpp's VANACORE_VERSION_TEXT, which release.yaml sets with kVersion)
- True Font shadow: a thickness (<area>.font.shadow.thickness, the shadow's letters fatter), the area's outline kept over it, down follows across until .shadow.y is set; the main menu's font line and its shadow in one box on /vana (box_span). The shadow's code into chatfont_shadow.h (chatfont.cpp back under the 1500 lines filelen allows). Ambient occlusion and reflections on /vana in 1 to 10 steps (Thickness, Character Smoothing and Sun Glint Off/Low/High, the reflections' reach under an advanced group); ao_chars 1.0, ao_soft_chars 0.5 and refl_dist 100 by default; Smoothing over frames off the panel and every file's temporal put back to 0.99 once (registry.cpp reset step 4)
- Water: the zone's floors and the sea's state (g_wfloor, g_sea, SEA_*) into d3d8_water_level.h, with the code that keeps them: d3d8_water.h under the 1500 lines filelen allows (1528 on main)
- VanaCoreApp: the splash checks GitHub for a newer App release and swaps in its DLL (SHA-256, signature, version checked; the old DLL kept to roll back); app.json carries the DLL's hash
- /vana window: green switches, a hide-the-list button at the bottom left, Debug window's tab bar sized to its tabs
- True Font: a soft shadow under the letters (<area>.font.shadow, blur, offset, opacity) in the outline's place; /vana rows for it
- AO rings removed (ao_rings, ao_ring_spacing): in a GPU-bound A/B they saved 0.66 ms a frame (3.6%), nothing at all when CPU-bound; ao_quality already sets the taps. Shadow, rain and grass rings stay
- Ambient occlusion rings cut harder: past each ring 60%, 40% and 25% of the taps (was 75%, 50%, 30%), and the floor for the blur's block a quarter of what it was (0.05 per pixel of the taps' disc), so the rings take effect from a disc of ~9 pixels out rather than doing nothing inside ~100 to 200 world units. Ring spacing 2 to 150 (was 5 to 60)
- /vana search: a row is found by its name only, not by its tooltip or its section's title (a font or colours row by its parts' names too)
- Launcher: --gui taken out (the start screen becomes a retail start app of its own; its last version is the commit before this)
- Launcher: --gui start screen drawn as the .vcaddon card (the /vana palette, VanaCore's logo, round corners, its own text boxes), and its console let go while it's up (Windows Terminal ignores ShowWindow). Kept here for the retail start app's own repo; taken out next
- Launcher: --gui without --ini reads vanacore.ini beside VanaCore.exe (its path had "\v", a vertical tab, for the backslash)
- Launcher: --gui start screen (work in progress): Retail / Private server, the server and a settings file picked before the game starts, handed on as --retail, --server and --ini (gui.cpp, gui.hpp)
- /vana: hybrid layout work in progress, and the Loading Screen and Zones pages named under Mods (loadscreen.lua, zonename.lua, reference.md, vanacore.example.ini: /vana > Mods > Loading Screen, Mods > Zones)
- /vana: hybrid layout work in progress (/vana3): a section drawn as panels (M.hy: card, begin, span, open, close, row, finish), a line across under a panel's heading and a faint line between its rows, flat by default (M.hy.FLAT, no box). /vana dlss and /vana fsr open Graphics at DLSS / FSR, and a sub-tab's name alone (/vana windows, /vana shadows) opens its page at it
- /vana: HUD Settings and HUD Presets are windows of the HUD Manager (gear and pen icons, resizable), the HUD page leaves the list of pages and Game Options' list opens the HUD Manager from its first entry. Preset names are cyan with a green tick on the loaded one, Bundled presets load from their names, Disable True Font in its own box before Default Font, Addon View icon green when on
- Debug window: no /vana debug label in the title bar

### Fixed
- /vana: the Experimental page is gone. Water Shader is the Mods page's (after Weather Effects, "(Experimental)" off its name, its banner in place), Normal maps are Graphics' own as Normals (WIP), after Depth of Field, and the Layers list names them so too. The Graphics page's search takes glow, elight, reflections, refl, normalmap and normals; the Mods page's water. A Graphics preset, /vana preset and the Copy Graphics Settings tip no longer speak of Experimental settings. vana 2.3
- /vana tidy, height fog keys and defaults, Texture Filtering's mode, weather looks and wind, Bounce Lighting off at night, fight watch, HUD scales. /vana: a warning banner heads every Advanced Settings box, the banner standard lives in draw.lua (M.banner, M.banner_height, M.wrap_lines, spacing in M.BANNER; text lines 17 px apart), Weather Effects and Snow Trails are the Mods page's with an Experimental banner in place of "(Experimental)" in their names, panels named in title case (Ambient Occlusion, Bounce Lighting, Height Fog, God Rays, Texture Filtering, Ink Lines), Character brightness without its x, Bounce Lighting's Quality is Detail (Soft to Sharp). Height Fog: Density and Thinning 0 to 100, Thickness under Density, Distance from Camera, Thickening stops below under Advanced Settings; defaults Density 0.01, Thickness 0.6, Glow Towards Sun low; fog_sun is fog_sunlight (0 to 10, as /vana shows it) and fog_g fog_glow (low, medium, high or a number), an old key moved on start (registry.cpp move_old_keys, times 5 for the sunlight) and in a preset as it's read (vana.lua M.old_preset_keys). Texture Filtering: Filtering (aniso: 0 the game's, 1 trilinear, 2 to 16 anisotropic) laid over whatever filter the game asks for, down a chain as far as it was filled, and Texture Sharpness (tex_sharp, up to 2 mip levels finer), both in gfx.h gfx_world_filter for both renderers; neither reaches the ground yet, and a temporary probe logs which check it fails (not built). Weather: Weather preview shows the game's own sky, fog and light for the picked weather (weatherpreview.lua), a weather the zone has no look for borrows another zone's (weatherlook.cpp, d3d8_weather_look.h), and the particles' wind has Fixed direction, Direction, Drift and Strength. Bounce Lighting: Off at Night fades it out 17:00-18:00 and in 05:30-06:30 outdoors (gfx_d3d12_gi_clock.h). Fight watch near an Aern logs the frame's lighting for the Al'Taieu white-out reports (fightwatch.cpp, d3d8_fightwatch.h). HUD scales for the cast bar and target window (hudwin_scale.h). In the docs and example ini
- Reflections: the ray-traced reflections' tree is split by the surface area heuristic (rtbvh.c: 16 slices an axis; the median where it finds no split, or where a leaf could pass 28 deep, the shader's walk keeping 30 nodes by) and the walk no longer reads and tests a node twice: the rays took about 10 ms at Bastok's Metalworks gate and take about 4. Surface Depth works with Ray Tracing as with Screen Space (the ray is bent by the floor's relief), is 0 to 20 in /vana for 0 to 2.0, and fades in from the player's feet over refl_bump_near (Surface Depth Fade). What moves (a door, a lift) is marked in the tree and the screen's picture of it stands over the tree's; a surface under cover that the sun doesn't reach (an arch, a recess) takes half the light, by a short ray up. The floor mask's narrow tops are found along the floor's own plane, so the mask no longer goes black as the camera pitches. Ray Tracing's rows are under a heading of their own in /vana. Defaults: Quality High, Roughness 5, Surface Depth 2 fading in over 30 yalms, Sun Glint High, Ray Tracing Resolution High with the effects reflected, Reflective Distance 150, no lift. In the docs and example ini
- VanaCore's installer is Inno Setup's (installer/vanacore.iss) and VanaCoreApp's own installer is gone (install.cpp). The setup is dark, on the App's backdrop with VanaCore's logo, titled "Install VanaCore by Vekien & Carver", each page headed with VanaCore's name and version; it suggests VanaCore beside FINAL FANTASY XI (the registry's install, one folder up) when the player can write there, else their own Programs folder, and turns down a folder they can't write to (Program Files). Build Installer (.github/workflows/installer.yaml) makes it from a release's zip, signed with the setup's uninstaller, onto that release as VanaCoreInstaller.exe: after release.yaml's draft, again after promote.yaml publishes it, or by hand
- Reflections: how wet the ground looks goes with the strength (refl: low a soft sheen at low angles, high a dark sharp mirror); refl_wet is read and no longer used, and Wetness is off /vana. The reflections' mask is a debug view of its own (14, Reflection mask), the narrow tops of things kept out of it; the mirrored effects' level is raised by the blur's radius too
- Water: the whole sea's mesh is a geometry clipmap (d3d8_water_sea.h sea_clipmap): even 2-yalm cells round the camera, 16 a side, then levels of cells twice the size, each with the finer level's square cut out and held to the world on its own grid so the triangles don't slide as the camera moves; each cell four triangles to its middle, the coarser cells along a finer square split at their sides' middles to meet its corners (no T joins). It was a 24 x 24 grid in cells by the cube of the step from the camera: a few cells 30 to 1,000 yalms across in view, long slivers to one point under the camera
- VanaCoreApp as VanaCore's installer (app/dll/install.cpp): run from a folder without VanaCore.exe, it asks where to put VanaCore, takes the newest release's zip from GitHub, unpacks it there with VanaCoreApp beside it, makes the shortcuts and an Apps & features entry, then opens the App; --uninstall takes it away again. installer/vanacore.iss: an Inno Setup 6 script for one setup exe with the whole package in it
- VanaCoreApp: tabs under the logo and profiles. FFXI (the install from the registry with a tick, else Locate: [app] ffxi and each profile's [client] retail.pol; VanaCore beside the app; Gamepad Config, the game's folder), Graphics ([graphics] renderer, effects), Pivot ([pivot] enabled and rootfolder, [pivot.order] on/off and up/down), Profiles (a named settings file each, vanacore.profile-<n>.ini copied from the one in use, VanaCore.exe --ini; vanacore.ini's [app.profiles] and [app] profile; renamed in place, deleted to the Recycle Bin) and About; Errors, red with its count, only when something's wrong and opened by itself, each with what fixes it. The footer: the profile (its pick-list above it) and START side by side in the middle. The tab panel darker with a soft inset shadow, the background 5% past covering the card (its border lines cut off); icons for them in symbols.ttf
- Water: a sea drawn twice, one sheet over the other, is the upper one's: Port Jeuno's under-sheet no longer the sea's level
- Target window: a name too long for the window goes onto two lines again with its True Font on, as the game has it (after its ':', else at the last space the first line fits by, the second 12 lower), where it was always one line and ran past a short window's edge. target.name.oneline (/vana > Target > Name > Name on one line) keeps it on one line, True Font or not. Tested in game. vanacore.example.ini: target.name.oneline
- Macro bar: Esc leaves a moved Button Edit box again. With macroeditoptions.move on, the box (Copy, Paste, Delete) was left on layer 5 so it's drawn over the macro bar; the layer (window +0x60) also orders the menu manager's list (0x1015C840 keeps 5 or more ahead of the rest), and each frame the manager gives the keys to the first window of it that can take them (0x1015E9B7). Esc handed the keys to the row, the row went in behind the box, and the next frame the box had them back: the menu couldn't be left without a relog. The layer is now the window's only while the manager draws its windows (hudwin_place.h: kDrawAll, 0x1015E3D0 detoured, raise before, lower after), for the item details too (itemdetails.move). Reported by Draugr; tested in game. docs/ffximain-offsets.md: the new pattern
- Sound: a sound that couldn't start no longer moves or fades out every sound. With max sounds reached the game hands a sound the handle -1, which the sound thread takes as every sound playing; a world sound's position (FUN_10038250, command 3) and stop (FUN_100369F0, command 5) send their kept handle checking it only for 0, so one that never started moved, quieted or faded out all of them (sounds cutting out on an AoE weaponskill on a pack). They send 0, no sound, for it instead. Whatever sound.max_sounds is, hooked as the sound thread starts (soundslots.cpp). Found by Settra. docs/reference.md: Sound slots

### Misc
- README: a Retail section (in active testing) with the latest installer's download (VanaCoreInstaller.exe on the latest release)
- Lint: back under the baseline. graphics.cpp's apply_grass is an include unit of its own (graphics_grass.h), draw_packet's half-pixel check is uncentre_half_pixels, and the zone DAT's section walk is one (zoneweather.cpp walk_sections, a Section each), which read_weathers and weatherlook.cpp's read_zone both take. cppcheck: members given initializers (registry.cpp's Value, Named, Move, StandInValue and Reset, hudwin_scale.h's Extra, targetwin_name.h's NameFrame), consts where nothing writes, the screenshot callback's vector and string by reference, the comma statements split, casts to float through void*, the RT up vector's local renamed and copied in, the backdrop strength's NaN case said as such, and the fight watch's draw-log hook only in VanaCore's build (its stub always said no)
- Release: VanaCore App released on its own (app.yaml: dev builds, signs, pushes VanaCoreApp.exe and .dll to vcdev and drafts an app-v<version> release; prod puts the tested draft's files into the vanacore build and the latest VanaCore release's zip, then publishes it, never marked latest). The exe is the last published App's while VCAPP_EXE_VERSION is unchanged. VanaCore carries the newest published App: release.yaml bundles it into every package, promote.yaml again after promoting (bundle_app.ps1). push_build.py --partial pushes a few files into a build without listing or deleting the rest
- docs/reference.md: Sound slots, what sound.max_sounds above 20 changes (the 26 walks VanaCore rewrites, the cache check before a loaded sound is freed among them; the status list kept at 20), and what more slots don't change: sound groups stopping each other, the 0x20 once-at-a-time bit, the 22 loaded sound files, voice stealing. World Sounds Volume covers the weather and the zones' and events' ambient loops (in soundmix.cpp since f2e4f0d), weather changing at once as it moves
- docs/ffximain-offsets.md: every place VanaCore hooks, patches or reads in FFXiMain.dll, feature by feature (132 sections, about 390 patterns): its setting, what it changes, each pattern with its source line, what's read back from the match, the CatsEyeXI addresses the source records, and how it copes with retail. Above the catalogue: how a signature becomes a hook (scan::find, scan::operand, detours, call rewrites, byte patches), what keeps the patterns working in retail (wildcards, read-back, alternatives, sigs::item_data_shift), and a watch list of what the audit can't see: the gamepad's fixed addresses in input.cpp, operands read past a pattern's end, fixed distances (kTargetPointer 0x2F4), structure fields written into patterns, and the patterns added since the 2026-10-31 audit. Linked from retail-signatures.md and reference.md

## <version>`), under New, Changed, Fixed and Misc: write the next version's section with its version bump.

## 0.9.9

### New
- **Snow Trails:** A new snow.sand setting (off by default) lets sand ground take footprints too, from the next zone.

### Changed
- **/vana:** Advanced Settings groups now show when Enable Advanced Graphics Settings is on, DLSS 5 has a heading of its own, and only the panels' Reset buttons remain.

### Fixed
- **Water:** The far sea now fogs to the sky over the horizon instead of the zone's flat grey, and a tree on the shore no longer leaves its crown in navy on the sea.
- **Name icons:** Name icons now stay clear of the name on ultrawide screens.
- **/vana:** Banners no longer tint their row under the mouse.

## 0.9.8

### New
- **Water:** VanaCore's water now mirrors the world around it, the shore, trees, walls, cliffs and characters, broken up by the waves, with the sky's own clouds and dusk colours in it (by Carver).
- **Water:** Rain now leaves spreading rings where it lands on VanaCore's water, none under roofs or bridges (by Carver).

### Fixed
- **Water:** Lake Mechieume should now be VanaCore's water from shore to shore, without a jagged line across it, and Jugner Forest's and East Sarutabaruta's rivers should run on unbroken (by Carver).
- **Water:** Fountains should no longer show bands of water by the screen's right edge with a large Background resolution, as in Bastok Markets (by Carver).

## 0.9.7

### New
- **Mass Grass:** A new Mega dense option under Coverage fills all the ground the game calls grass, not only its green spots, for thicker grass in places like Konschtat Highlands.
- **Shadows:** A new Sharp shadow fade setting under Advanced Settings sets how gradually the sharp shadows near you blend into the softer ones farther out.

### Changed
- **Shadows:** Sharp shadow range is back to 10 by default, and thin shadows past it should now soften gradually as you walk instead of popping in and out.
- **Mass Grass:** Dry grass now only grows outdoors.

### Fixed
- **Mass Grass:** Grass should no longer grow on the floor of the Windurst Mog House.

## 0.9.6

### New
- **Ink Lines:** Mass Grass can now have its own ink lines, with their own darkness, width, edge sensitivity and fade, under Ink lines > Grass (Grass darkness starts at Off).
- **/vana:** Every panel has a Reset button on its heading (click it twice) that puts everything in the panel back to its default, switches included.

### Changed
- **Addons:** VanaStore now loads on its own at start, like /vana, and stays off once you switch it off.

### Fixed
- **Shadows:** Shadows on snow and other rounded ground should no longer be cut off or vanish as the camera moves under a low sun, such as at dawn and dusk in Qufim Island, Xarcabard, the Dunes, Sarutabaruta and Windurst Woods.
- **/vana:** Resetting a panel should no longer leave switches such as Blend with the game's shading or Dry grass on, and Mass Grass's reset should now also clear its old hidden settings, such as the old tuft limit that thinned the grass.

## 0.9.5

### New
- **Mass Grass:** Grass now grows shorter toward where it ends and as it climbs toward its steepest slope, instead of stopping at full height in a line (along La Theine Plateau's hills, for one).
- **Mass Grass:** Grass wholly outside the camera's view is now skipped.
- **Mass Grass:** An eye on each Grass Library row shows that plant alone.
- **Addons:** Addons can now tell which server the game is on.

### Changed
- **Mass Grass:** How much grass is drawn now follows Range and Quantity alone.
- **Mass Grass:** Grass is now lit by its ground's slope as the game lights it, so it should match the ground through dawn, dusk and night.
- **Mass Grass:** Some zones now have their own path padding (none in Wajaom Woodlands), and the slider is locked there.
- **Mass Grass:** New defaults: 150 yalm range, full quantity, shorter grass, no flowers and dry grass off.
- **Water:** VanaCore's water is now off in 87 zones with no water of their own, such as the Promyvions, Castle Zvahl, Crawlers' Nest, Xarcabard and the battlefields.
- **/vana:** The Mass Grass panel is reworked: Range in tens of yalms, Quantity and Height as percents, and an Advanced Settings group.

### Fixed
- **Shadows:** La Theine Plateau's hills should no longer have dark squares down their slopes under a high sun.
- **Shadows:** Mass Grass should no longer look grey all over with shadows on and ambient occlusion off.
- **Shadows:** Shadows under and on trees should no longer flicker with Shadows from things off screen turned off (Wajaom Woodlands).
- **Water:** The water's glint should no longer come and go as the camera moves where the walls are unlit (Lower Jeuno).
- **Sliders:** With flat sliders on, the party list's HP, MP and TP bars should no longer be drawn as sliders.

## 0.9.4

### Changed
- **Water:** VanaCore's water is now also off in the Sea of Al'Taieu's zones (Al'Taieu, the Grand Palace of Hu'Xzoi, the Garden of Ru'Hmet and Empyreal Paradox), leaving the game's own water there.

### Fixed
- **Tooltips:** The chat logs should no longer drop down under an item's details when they're taller than 12 rows.

## 0.9.3

### Changed
- **/vana:** Client's About and VanaCore tabs are now one, Client > VanaCore, with the banner and the version at the top.
- **Water:** VanaCore's water is off in Alzadaal Undersea Ruins, leaving the game's own water there.

### Fixed
- **Rain:** Rain should no longer fall in indoor zones such as Monastic Cavern, Qulun Dome, the Boyahda Tree and the Temple of Uggalepih.
- **Mass Grass:** Beadeaux and Beadeaux [S] should have grass again.

## 0.9.1

### Changed
- **Rain:** VanaCore's rain now falls only in zones that have rain of their own, in the server's rain as in thunder.

### Fixed
- **Rain:** Phomiuna Aqueducts should no longer have rain indoors.
- **Water:** Selbina's ferry's lower deck should no longer be drawn as water, or leave patches of water behind as it sails.

### Misc
- **Source:** VanaCore's source is now on GitHub.
