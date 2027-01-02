-- Curbside 1.5, a car dealership mod: the phone store. New cars, used cars that change every game
-- day, free delivery the next morning or rush delivery, and selling cars you bought.
-- Needs VISE with Luau, and plugins\curbside.asi, which does the actual buying
-- and selling. This script only shows menus and asks. The plugin checks every price itself.
-- Orders, and which cars were bought used, are kept inside your story saves. An order is
-- paid when the car arrives, so loading an older save never loses money.
-- A car can also be advertised: a private buyer turns up after a while and pays more. You
-- meet the buyer at a spot on the map and are paid in cash or by BuckMe, or you sell
-- without a meeting for a bit less.
-- Dealers also take one of your cars in trade, and you pay the difference.
-- Buyers at a meeting are honest, haggle, or are sketchy. My Listings shows who it is.
-- Some sketchy buyers are robbers: they pull a gun, or a knife, when you hand the car over. Focus on them and
-- pay (hold Y) or decline (hold Q; both can be changed), pull your own gun or run.
-- Crash it on the way to the meeting and the buyer complains and pays less.
-- Wrecks you have in a car bought in a store are kept there too, and lower its price.
-- A stolen car can turn up again: with a GPS tracker most of the time, without one now and then.
-- Then it is on the map, guarded. Drive it away and it goes back to your garage, looking as it did.
-- Every car you buy becomes the standard version of its model the first time it is out.
-- Story mode only, game build 1.0.2.1. Copyright (c) 2026 HoodRaticus. GPL-3.0-or-later, see the source folder of the release.
--
-- Open it with the CURBSIDE tile on the phone, or with Numpad + if the tile is missing. Keys can be changed under Settings.
-- Up and Down move, Enter picks, Backspace goes back. Q and E jump a page.
-- On the game's own phone, Enter and Backspace work the same way while it is out.
--
-- Do not ask about key codes of 0x80 or higher here. See docs/TECHNICAL.md.

local UI = require("ui_kit")

-- Languages, see the block "the player's language" below. Filled there, used by everything that shows words.
local cfg = {}

-- A page that is not drawn while a question covers it. VISE draws all open pages, and only 360 pieces (a letter is one)
-- fit on the screen for all mods together: with the hidden page too, the end of the question was missing.
local function menu(title, rows, options)
    local shown = cfg.t(title)
    local page = UI.menu(shown == title and title or cfg.upper(shown), rows, options)
    local draw = page.draw
    page.draw = function(self, on_top)
        if on_top ~= false then
            local now = cfg.t(title)
            if now ~= shown then -- the language changed while the page is open
                shown = now
                self.title = now == title and title or cfg.upper(now)
            end
            cfg.drawing = true -- from here every word of the page goes through cfg.t
            draw(self, on_top)
            cfg.drawing = false
        end
    end
    return page
end

-- What the player can change under Settings. Kept in scripts\.data\curbside.json, the same for every save.
-- open, yes, no: key codes. yes buys at a dealer and accepts, never both at the same time.
-- speed: 1 slower, 2 normal, 3 faster. rob: 1 off, 2 rare, 3 normal, 4 increased.
cfg.open, cfg.yes, cfg.no, cfg.speed, cfg.rob, cfg.icons, cfg.names = 0x6B, 0x59, 0x51, 2, 3, true, {
    [0x09] = "Tab", [0x14] = "Caps Lock", [0x21] = "Page Up", [0x22] = "Page Down", [0x23] = "End", [0x24] = "Home",
    [0x2D] = "Insert", [0x2E] = "Delete", [0x6A] = "Numpad *", [0x6B] = "Numpad +", [0x6D] = "Numpad -", [0x6E] = "Numpad .",
    [0x6F] = "Numpad /",
}
cfg.typed = 0 -- until when a key press for the settings can still be felt
cfg.standard = { open = cfg.open, yes = cfg.yes, no = cfg.no }
for i = 0, 9 do
    cfg.names[0x30 + i] = tostring(i)
    cfg.names[0x60 + i] = "Numpad " .. i
end
for i = 1, 12 do
    cfg.names[0x6F + i] = "F" .. i
end
-- Keys that can't be picked, with the reason that is shown.
cfg.refused = { [0x0D] = "Enter is for the menus", [0x1B] = "Esc is for the game's menu", [0x20] = "Space is for jumping and braking",
    [0x10] = "Shift is for running", [0x11] = "Ctrl is used by the game", [0x12] = "Alt is used by the game" }
for code = 0x25, 0x28 do
    cfg.refused[code] = "The arrow keys are for the menus and the phone"
end
for code = 0x41, 0x5A do
    local letter = string.char(code)
    if string.find("WASD", letter, 1, true) then
        cfg.refused[code] = letter .. " is for walking and driving"
    else
        cfg.names[code] = letter
    end
end

-- ---- the player's language ----
-- Everything in this script, the plugin and the save is English. Words are only swapped the moment they are shown:
-- notices, menus, questions, the hold-to prompts and the names on the map. What has no translation stays English.
-- A language is a file in scripts\lib: pairs of an English text and its translation, {1} {2} for the parts that change.

cfg.lang = "auto" -- or a code from cfg.languages: what the player picked under Settings, General
cfg.languages = { { "en", "English" } }
for _, code in ipairs({ "de", "fr", "es", "pt" }) do
    local found, file = pcall(require, "curbside_" .. code)
    if found and type(file) == "table" and type(file.texts) == "table" then
        table.insert(cfg.languages, { code, tostring(file.name), file.texts })
    else
        vise.log("[curbside] STORE no language file " .. code .. ": " .. string.sub(tostring(file), 1, 150))
    end
end
-- What the game answers when asked: joaat of its own short names (src/recorder/language_codes.py).
-- Languages we don't have yet stay English.
-- Spain and Latin America share a file, and so do Brazil (pt) and Portugal (pt-eu).
cfg.codes = {
    [140877528] = "en", [1691048154] = "de", [2853658953] = "fr", [3243970756] = "es", [2744404208] = "es", -- es-mx
    [3167024960] = "pt", [1162515625] = "pt", -- pt-eu
}
cfg.lang_at, cfg.clock = 0, 0
cfg.letter = "[\1-\127\194-\244][\128-\191]*" -- one letter, also one of several bytes

function cfg.letters(text)
    local _, n = string.gsub(text, cfg.letter, "")
    return n
end

-- string.upper leaves letters such as ä alone.
function cfg.upper(text)
    text = string.gsub(string.upper(text), "ß", "SS")
    return (string.gsub(text, "\195([\160-\182\184-\190])", function(c)
        return "\195" .. string.char(string.byte(c) - 32)
    end))
end

-- Takes a language into use. nil: English.
function cfg.speak(code)
    if cfg.code == code then
        return
    end
    cfg.code, cfg.words = code, nil
    for _, l in ipairs(cfg.languages) do
        if l[1] == code and l[3] then
            local words = { texts = l[3], forms = {}, done = {}, kept = 0 }
            for key, text in pairs(l[3]) do
                if string.find(key, "{1}", 1, true) then
                    local order = {}
                    local pattern = string.gsub(key, "[%^%$%(%)%%%.%[%]%*%+%-%?]", "%%%0")
                    pattern = string.gsub(pattern, "{(%d)}", function(n)
                        table.insert(order, n)
                        return "(.+)"
                    end)
                    table.insert(words.forms, { "^" .. pattern .. "$", text, order, #key })
                end
            end
            table.sort(words.forms, function(a, b) -- the one that says most first
                return a[4] > b[4] or a[4] == b[4] and a[1] < b[1]
            end)
            cfg.words = words
        end
    end
    vise.log("[curbside] STORE language: " .. tostring(code) .. (cfg.words and "" or ", shown in English"))
end

-- Only called when there is something to show, and then every 2 seconds at most.
function cfg.listen()
    if cfg.clock < cfg.lang_at then
        return
    end
    cfg.lang_at = cfg.clock + 2
    local code = cfg.lang
    if code == "auto" then
        local ok, n = pcall(vise.native.call, "LOCALIZATION::GET_CURRENT_LANGUAGE", "->i32")
        code = ok and type(n) == "number" and cfg.codes[n % 4294967296] or "en"
    end
    cfg.speak(code)
end

-- A text with parts that change, such as "Wrong {1}." whole: no part may run on into the next sentence.
function cfg.fill(text, whole)
    for _, form in ipairs(cfg.words.forms) do
        local got = { string.match(text, form[1]) }
        local good = got[1] ~= nil
        for _, part in ipairs(got) do
            good = good and not (whole and string.find(part, "[%.!%?]\"? "))
        end
        if good then
            local parts = {}
            for i, n in ipairs(form[3]) do
                parts[n] = got[i]
            end
            return (string.gsub(form[2], "{(=?)(%d)}", function(also, n) -- {=1}: this part has a translation too
                return also == "=" and cfg.find(parts[n]) or parts[n]
            end))
        end
    end
    return nil
end

-- nil: no translation.
function cfg.find(text)
    local texts = cfg.words.texts
    local found = texts[text] or cfg.fill(text, true)
    if found then
        return found
    end
    if string.sub(text, -1) == "." then -- the plugin's sentences have no full stop at the end
        local bare = string.sub(text, 1, -2)
        found = texts[bare] or cfg.fill(bare, true)
        if found then
            return found .. "."
        end
    end
    local all, missing = {}, false
    for sentence in string.gmatch((string.gsub(text, "([%.!%?]\"?) ", "%1\n")), "[^\n]+") do
        local one = sentence ~= text and cfg.find(sentence) or nil
        missing = missing or one == nil
        table.insert(all, one or sentence)
    end
    if not missing then
        return table.concat(all, " ")
    end
    return cfg.fill(text, false) or #all > 1 and table.concat(all, " ") or nil
end

-- The words to show for an English text.
function cfg.t(text)
    if type(text) ~= "string" or text == "" then
        return text
    end
    cfg.listen()
    local words = cfg.words
    if words == nil then
        return text
    end
    local done = words.done[text]
    if done == nil then
        local option, rest = string.match(text, "^(.-)(   %d+ / %d+)$") -- a row you turn left and right
        done = option and (cfg.find(option) or option) .. rest or cfg.find(text) or text
        if words.kept >= 800 then -- prices make new texts all the time
            words.done, words.kept = {}, 0
        end
        words.done[text], words.kept = done, words.kept + 1
    end
    return done
end

-- VISE's copy of the game's bold letters has no capitals with dots or accents, and takes thin ones of another font.
-- So the plain capital is drawn and the rest is put on it here. Boxes of a mark: left, top, width and height, in parts
-- of the letter's height, from the middle of its top. No slanted lines: the game squashes small ones into a diamond.
cfg.plain, cfg.marks = { ["ß"] = "b", ["¿"] = "?", ["¡"] = "!" }, {}
for mark, letters in pairs({
    dots = "ÄA ËE ÏI ÖO ÜU", acute = "ÁA ÉE ÍI ÓO ÚU", grave = "ÀA ÈE ÌI ÒO ÙU", hat = "ÂA ÊE ÎI ÔO ÛU", wave = "ÃA ÑN ÕO", tail = "ÇC",
}) do
    for letter, bare in string.gmatch(letters, "(\195[\128-\191])(%u)") do
        local small = "\195" .. string.char(string.byte(letter, 2) + 32)
        cfg.plain[letter], cfg.plain[small], cfg.marks[letter] = bare, string.lower(bare), mark
    end
end
cfg.strokes = {
    dots = { { -0.22, -0.245, 0.13, 0.13 }, { 0.09, -0.245, 0.13, 0.13 } },
    acute = { { 0.05, -0.3, 0.17, 0.05 }, { 0.01, -0.25, 0.17, 0.05 }, { -0.03, -0.2, 0.17, 0.05 }, { -0.07, -0.15, 0.17, 0.05 } },
    grave = { { -0.22, -0.3, 0.17, 0.05 }, { -0.18, -0.25, 0.17, 0.05 }, { -0.14, -0.2, 0.17, 0.05 }, { -0.1, -0.15, 0.17, 0.05 } },
    hat = { { -0.07, -0.3, 0.14, 0.05 }, { -0.12, -0.25, 0.24, 0.05 }, { -0.17, -0.2, 0.15, 0.05 }, { 0.02, -0.2, 0.15, 0.05 },
        { -0.22, -0.15, 0.15, 0.05 }, { 0.07, -0.15, 0.15, 0.05 } },
    wave = { { -0.25, -0.2, 0.08, 0.1 }, { -0.17, -0.26, 0.14, 0.1 }, { -0.03, -0.23, 0.06, 0.1 }, { 0.03, -0.2, 0.14, 0.1 }, { 0.17, -0.26, 0.08, 0.1 } },
    tail = { { -0.01, 1, 0.09, 0.08 }, { -0.1, 1.08, 0.18, 0.07 } },
}

function cfg.bare(text)
    return (string.gsub(text, "\195[\128-\191]", function(letter)
        return cfg.marks[letter] and cfg.plain[letter] or nil
    end))
end

cfg.kit_text, cfg.kit_measure = UI.draw.text, UI.draw.measure
UI.draw.measure = function(text, size, face, tracking)
    text = cfg.drawing and cfg.t(text) or text
    if (face == "heavy" or face == "condensed") and string.find(text, "\195", 1, true) then
        text = cfg.bare(text)
    end
    return cfg.kit_measure(text, size, face, tracking)
end
UI.draw.text = function(text, x, y, o)
    text = cfg.drawing and cfg.t(text) or text
    -- A question's heading with a long name in it: smaller, so it is not cut off (HoodRaticus's screenshot, "PENUMB...").
    if o and o.face == "condensed" and o.max_width and o.max_width == UI.look.alert.title_w then
        local wide = cfg.kit_measure(cfg.bare(text), o.size, o.face, o.tracking)
        if wide > o.max_width then
            o.size, o.tracking = o.size * o.max_width / wide * 0.98, (o.tracking or 0) * o.max_width / wide * 0.98
        end
    end
    if o == nil or not o.capline or o.face ~= "heavy" and o.face ~= "condensed" or not string.find(text, "\195", 1, true) then
        return cfg.kit_text(text, x, y, o)
    end
    local Draw, gap = UI.draw, o.tracking or 0
    local w, h = cfg.kit_text(cfg.bare(text), x, y, o)
    local function wide(part)
        return cfg.kit_measure(part, o.size, o.face, gap)
    end
    local all = wide(cfg.bare(text))
    local left = o.align == "right" and x - all or o.align == "center" and x - all / 2 or x
    local cap, before = Draw.cap_height(o.size, o.face), ""
    for letter in string.gmatch(text, cfg.letter) do
        if cfg.marks[letter] then
            local bare = cfg.plain[letter]
            local middle = left + wide(before .. bare) - wide(bare) / 2
            for _, s in ipairs(cfg.strokes[cfg.marks[letter]]) do
                Draw.rect(middle + s[1] * cap, y + s[2] * cap, s[3] * cap, s[4] * cap, o.color)
            end
            letter = bare
        end
        before = before .. letter
    end
    return w, h
end

-- A question or a page of text. The kit cuts these into words, so they are swapped before it gets them.
function cfg.alert(o)
    local hints = {}
    for i, h in ipairs(o.hints) do
        hints[i] = { h[1], cfg.upper(cfg.t(h[2])) }
        if cfg.words == nil then
            hints[i] = h
        end
    end
    local title = cfg.t(o.title)
    o.title, o.body, o.hints = title == o.title and title or cfg.upper(title), cfg.t(o.body), hints
    return UI.alert(o)
end

cfg.version = "1.5.3"
local APP = "curbside"
local ICON = "curbside_icon.png"
local TILE_RETRY = 10    -- seconds between tries to put the tile on the phone
local POLL = 0.1         -- how often the tile is checked
local ANSWER_TIME = 3    -- seconds the plugin has to send the car list
local DEAL_TIME = 60     -- seconds a deal can take before we stop waiting
local BOOK = "Dealership Mod"  -- our name inside the story save
local BOOK_CHECK = 2     -- seconds between checks for a newly loaded save
local ORDER_CHECK = 5    -- seconds between looks at the game's date while a car is on order
local ORDER_RETRY = 120  -- seconds before a delivery that couldn't be made is tried again
local ORDER_LIMIT = 5
local ORDER_LIFE = 4     -- days until an order that can't be delivered is dropped
local OPENING_HOUR = 8
local CARS_KEPT = 60
local WRECKS_KEPT = 40
local LOOKS_KEPT = 20    -- bought cars that have not been out yet, so are not the standard version yet
local ADS_LIMIT = 5
local AD_SAVE = 15          -- seconds between notes of the time left
local CLEAN_TITLE, NEVER_WRECK = 1, 2
local NO_MEETING = 4         -- added to an ad's claims when you sell without meeting, for 10% less
-- The one switch for tests. On: short waits, nearly every buyer is sketchy and nearly all of those rob you.
-- Off in the real mod.
local TESTING = false
-- Seconds until a buyer turns up at a fair price: 5.5 to 23 minutes (HoodRaticus)
local AD_WAIT = TESTING and { 60, 180 } or { 330, 1380 }
-- Who turns up at a meeting. 2 in 5
-- are sketchy (HoodRaticus). sign: chance of each warning sign, in percent. cash: only pays cash.
-- low: chance of a lower offer once they see the car, and how much lower. push: what holding
-- out for your price does: they pay it, or meet you halfway. Otherwise they walk off.
local HONEST, HAGGLER, SKETCHY = 1, 2, 3
local BUYERS = {
    -- alley, lot: how many percent want to meet there. The rest: in the street
    [HONEST] = { alley = 5, lot = 35, share = TESTING and 0.05 or 0.38, sign = 12, cash = 0.15, low = 0, push = { 1, 0 } },
    [HAGGLER] = { alley = 5, lot = 35, share = TESTING and 0.05 or 0.22, sign = 12, cash = 0.15, low = 0.75, off = { 0.08, 0.18 }, push = { 0.45, 0.35 } },
    [SKETCHY] = { alley = TESTING and 55 or 50, lot = TESTING and 45 or 30, share = TESTING and 0.90 or 0.40, sign = 60, cash = 0.70, low = 0.5, off = { 0.20, 0.35 }, push = { 0.25, 0.25 } },
}
local NO_SIGN = 10           -- percent of sketchy buyers who show no warning sign at all
-- Robberies. Every chance is rolled here, the plugin only plays it out.
-- Percent of sketchy buyers who rob you, by the setting: off, rare, normal, increased (HoodRaticus).
-- Of all buyers: none, 1 in 17, 1 in 5, 1 in 3.
cfg.odds = { 0, 15, TESTING and 95 or 50, TESTING and 95 or 85 }
cfg.paces = { 2, 1, 0.5 } -- how long buyers take, by the setting
-- Lying about a stolen or rebuilt car's title (HoodRaticus). How many percent of buyers notice, by what the car would
-- bring with a clean title: up to, percent. The dearer the car, the better they look.
cfg.notice = TESTING and { { math.huge, 80 } } or { { 20000, 25 }, { 50000, 40 }, { 100000, 55 }, { 170000, 70 }, { math.huge, 80 } }
-- What one who noticed does, in percent: rob you (by the robbery setting, so Never stays never), or take it anyway.
-- Of the rest, this many offer less and the others walk away.
cfg.notice_robs, cfg.notice_takes, cfg.notice_offers = { 0, 10, 20, 30 }, 5, 60
cfg.stolen_sales = 1 -- cars off the street that can be for sale at the same time
local SHOT_PAID = 0.03       -- chance that they shoot although you paid
local SHOT_DECLINED = 0.35   -- and when you decline
local GUN_FIGHTS = 0.5       -- chance that they shoot when you pull a gun. Otherwise they run
-- What robbers carry (HoodRaticus: different small arms, a knife is rare). The numbers are places in the plugin's list
-- (guns.h) and are kept in the save: never change the order. share: of 100 robbers. knife: comes at you instead of shooting.
cfg.weapons = { [0] = { "Klose K17", share = 25 }, { "Duke 1922", share = 20 }, { "Scorpio Nipper .38", share = 15 },
    { "Hawk & Little .38", share = 15 }, { "Duke Mustang .357", share = 10 }, { "Switchblade", share = 5, knife = true },
    { "Hunting Knife", share = 5, knife = true }, { "Wortham W-10", share = 3 }, { "Shrewsbury Hobo", share = 2 } }
cfg.knife_fights = TESTING and 0.5 or 0.2 -- chance that one with a knife comes at you when you pull a gun
cfg.knife_declined = TESTING and 0.9 or 0.35 -- and when you decline
cfg.test_order = { 5, 1, 3, 6, 7, 8, 2, 4, 0 } -- for tests: one after the other, so that all of them are seen
cfg.tested = 0 -- how many of those have been seen
-- What the game itself does with Y, the standard key to buy: interact_lockon_y, context_y
local BUY_CONTROLS = { 0x09A92B8B, 0xD51B784F }
local KEY_FOCUS = 0x02       -- right mouse button. Only asked if the game can't tell who you focus on
-- What the game itself does with E and Q near a person. Held off while you can answer:
-- interact_lockon_rob, interact_lockon_y, interact_rob, context, context_y, loot, loot2, talk, pickup, cover, surrender
local ROBBED_CONTROLS = {
    0x9FA5AD07, 0x09A92B8B, 0xEA77A57E, 0xB73BCA77, 0xD51B784F, 0x41AC83D1,
    0x399C6619, 0x7DCA9C75, 0xE6360A8E, 0xDE794E3E, 0xDB8D69B8,
}
local CALL_LIMIT = 130       -- seconds before you may call a car anyway, if the plugin stays silent
local call_wait
local in_car = 0 -- while a buyer waits: 0 on foot, 1 in the car they want, 2 in another. The plugin looks
local came_in = 0 -- the last car the player was in: 1 or 2, 0 none yet
local won_car_out -- the car won back still stands in the street, or the game still counts it as out
-- Stolen cars. GPS_PRICE is only shown: the plugin takes it. A tracker is gone with the car.
local GPS_PRICE = 1000
cfg.gps_advanced = 2500 -- or the difference, for a car with a normal one (HoodRaticus)
cfg.gps_sure = TESTING -- in a test build a tracker always finds it
local GPS_FINDS = { 0.80, 0.95 } -- chance that the tracker finds the car: the normal one, the advanced one
local TIP = TESTING and 0.50 or 0.20 -- chance of a tip without a tracker
local HUNT_WAIT = TESTING and { 60, 120 } or { 360, 1440 } -- seconds until it turns up: 3 to 12 hours in the game
local HUNT_TIME = 2880       -- seconds to get it back: a day in the game. Stands still while you are there
local HUNT_RETRY = 60        -- seconds before asking for a place on the map again
local AFTER_LOAD = 5         -- seconds after a load before a car is marked again
-- The robber can bring friends (HoodRaticus: one to three attackers, two was too easy). Chances of two and of three. Otherwise alone
cfg.gang = TESTING and { 0.30, 0.60 } or { 0.40, 0.35 }
local THEFTS_LIMIT, DRESS_LIMIT = 3, 3 -- stolen cars kept, and cars that still have to get their old look
local PARTS_BOOK = " parts " -- after BOOK, with a number: how one stolen car looked
local HIDING, FOUND, WON = 1, 2, 3
local HOLD_TIME = 1          -- seconds to hold the key
local ANSWER_LIMIT = 25      -- seconds to answer. After that it counts as declining
local INITIALS = "ABCDEGHJKLMNPRSTVW"
local SURNAMES = {}
for name in string.gmatch("Abbott Acosta Aguilar Alvarez Amador Andrade Arroyo Ayala Banks Barlow Barros Batista Beaumont Becker "
    .. "Benitez Blanco Booker Bowen Brandt Briggs Bryant Burgos Byrne Cabrera Calloway Campos Cardoso Carver "
    .. "Castillo Chandler Chavez Chen Cordero Costa Crawford Cruz Dalton Dawson Delgado Desmond Diaz Dixon Donovan "
    .. "Dorsey Duarte Dupree Duval Ellis Emerson Espinosa Estrada Everett Farrell Ferro Figueroa Finley Fletcher "
    .. "Flores Fontaine Foster Franco Fuentes Gaines Galloway Garner Gibbs Goodwin Grady Greco Guerra Haines Hampton "
    .. "Harlan Hayes Herrera Hobbs Hollis Huang Hughes Ibarra Ingram Iverson Jarvis Jensen Jimenez Joyner Keller "
    .. "Kemp Khan Kowalski Lamar Larkin Leblanc Leon Lindgren Lombardi Lowery Lozano Lugo Maddox Maldonado Marino "
    .. "Marsh Mathis Medina Mercado Mercer Molina Montes Moreno Morrow Munoz Nash Navarro Nguyen Nolan Novak Nunez "
    .. "Ochoa Odom Okafor Olsen Ortega Ortiz Osborne Pacheco Padilla Palmer Parrish Patel Paxton Peralta Petrov "
    .. "Pierre Pruitt Quinn Quintero Ramsey Randall Reyes Rhodes Rizzo Rojas Romano Rosario Rourke Russo Salazar "
    .. "Santos Sawyer Schultz Sheridan Silva Sims Slater Soto Stokes Suarez Sutton Tanaka Tate Thorne Toussaint "
    .. "Trujillo Tucker Valdez Vance Vargas Vega Velez Vickers Wade Walsh Watts Weaver Whitaker Wilder Xiong Yates "
    .. "Zamora", "%a+") do
    table.insert(SURNAMES, name)
end
local NICE_WORDS = { "Can't wait to see it!", "Is it still for sale?", "I'll bring the money.", "Looks great!", "Need it for work." }
local ODD_WORDS = { "Come alone.", "No questions, ok?", "Don't tell anyone.", "Need it tonight.", "Leave your phone." }
-- Asking prices, in percent of the fair price, and how much longer each one takes.
local ASKS = { { 90, 0.5 }, { 95, 0.75 }, { 100, 1 }, { 105, 2 }, { 110, 4 } }
-- The word for how fast a buyer comes: the asking price and the "Buyers come" setting together.
function cfg.pace_word(pace)
    pace = pace * cfg.paces[cfg.speed]
    return pace < 0.5 and "Very fast" or pace == 0.5 and "Fast" or pace < 1 and "Fairly fast"
        or pace == 1 and "Normal speed" or pace <= 2 and "Slowly" or "Very slowly"
end
local ANGRY = 0.9            -- what is left of the price when you crash on the way to the buyer
local NOTICE_SIZE = 44   -- letters that fit on one of the game's notices
local NOTICE_GAP = 5
-- How wide each letter is on a notice, from the space to ~, and how wide a line can be. Measured from 22 screenshots
-- (src/recorder/notice_width.py). A longer text gets a second line, and then the game's place for the picture is taller.
local NOTICE_WIDE = 2700
local LETTERS = {
    61, 57, 74, 132, 115, 163, 136, 34, 75, 75, 96, 118, 43, 71, 48, 86, 117, 96, 114, 122, 125, 121, 128, 118,
    128, 121, 43, 50, 111, 121, 111, 103, 193, 145, 117, 139, 133, 118, 116, 144, 153, 49, 118, 136, 115, 186, 153, 155,
    132, 146, 130, 119, 123, 141, 139, 187, 128, 134, 126, 57, 89, 57, 93, 96, 68, 107, 126, 111, 127, 120, 85, 124,
    116, 38, 54, 111, 55, 182, 116, 127, 121, 121, 73, 96, 81, 120, 103, 163, 107, 97, 107, 71, 54, 71, 143,
}
local ROWS = 8           -- rows on a page: more than this and VISE runs out of drawing pieces
local NO_ITEM = "00000000|00000000"
local RELEASE_TIME = 0.4 -- keep the phone's own controls off this long after closing

-- The phone's own up, down, left, right, accept and back. Held off while the store is
-- open, so the arrows and Enter don't also move around the phone behind it.
local PHONE_CONTROLS = {
    0x911CB09E, 0x0DC15ADD, 0x6319DB71, 0x4403F97F, 0xB1DA5574, 0x05CA7C52,
    0xAD7FCC5B, 0x1AF81D9E, 0xA65EBAB4, 0x65F9EC5B, 0x82A9B758, 0xDEB34313,
    0x43DBF61F, 0x37933367, 0xC7B5340A, 0x308588E6, 0x22A3B800, 0x156F7119,
}

-- What Enter and Backspace become on the game's phone: the plugin presses the phone's own key.
local PHONE_KEYS = { [0x0D] = "key|1", [0x08] = "key|2" }

local clock = 0
local help_at = 0
local tile, icon_key, notice_key, tall_key = nil, nil, nil, nil
local tile_try, tile_check = 0, 0
local tile_off = false
local last_said = nil
local waiting = nil -- "list", "meet" or "deal"
local waiting_until = 0
local release_until = 0
local claimed = false
local meeting = nil -- the item whose buyer is at the marked spot. The plugin does the rest
local todo = nil -- run after the menu has finished its own tick
local deal = nil -- the request the plugin is working on
local offer = nil -- the car for sale the player stands at, at a dealer: id, name, price, held
local notices, notice_at = {}, 0 -- each waiting notice: text, and key, what it is about
local robbed = nil -- the robbery going on: its ad, its save, and until when you can answer
local function empty_book()
    return { helped = false, cars = {}, orders = {}, gone = {}, wrecks = {}, ads = {}, looks = {}, thefts = {}, dress = {}, gps = {}, titles = {}, extras = {} }
end
local book = empty_book()
local book_seen, book_ok, book_dirty = -1, false, false
local book_check, order_check, ad_save, theft_save = 0, 0, 0, 0

local function say(text)
    if text ~= last_said then
        last_said = text
        vise.log("[curbside] STORE " .. text)
    end
end

local function phone()
    local g = vise.gameui
    if type(g) == "table" and type(g.phone) == "table" then
        return g.phone
    end
    return nil
end

-- Takes back what was not shown yet about something, because it changed (HoodRaticus: notices kept coming about a buyer
-- who was turned down). Everything about a buyer has the car's item as key. Things that stay true until
-- that buyer is gone, like "Wrong car", have a "+" behind it and only go with all = true.
local function hush(key, all)
    for i = #notices, 1, -1 do
        if notices[i].key == key or all and notices[i].key == key .. "+" then
            table.remove(notices, i)
        end
    end
end

-- A notice shows two short lines, so longer texts go out as several, one after another.
-- key: what it is about, for hush(). Without one it is always shown.
local function tell(text, key)
    say(text)
    table.insert(notices, { text = text, key = key, whole = true })
end

-- The next notice. The words are only swapped and cut up now: notices can wait for a while, and the player may have
-- changed the language since.
local function next_notice()
    local first = table.remove(notices, 1)
    if not first.whole then
        return first.text
    end
    local lines, line = {}, ""
    local function put(piece)
        if line ~= "" and cfg.letters(line) + cfg.letters(piece) + 1 > NOTICE_SIZE then
            table.insert(lines, line)
            line = piece
        else
            line = line == "" and piece or line .. " " .. piece
        end
    end
    -- Sentences stay whole if they can. Only one too long for a notice is split.
    for sentence in string.gmatch((string.gsub(cfg.t(first.text), "%. ", ".\n")), "[^\n]+") do
        if cfg.letters(sentence) <= NOTICE_SIZE then
            put(sentence)
        else
            for word in string.gmatch(sentence, "%S+") do
                put(word)
            end
        end
    end
    table.insert(lines, line)
    for i = #lines, 2, -1 do
        table.insert(notices, 1, { text = lines[i], key = first.key })
    end
    return lines[1]
end

local function two_lines(text)
    local wide = 0
    for letter in string.gmatch(text, cfg.letter) do
        wide = wide + (LETTERS[string.byte(cfg.plain[letter] or letter) - 31] or 120)
    end
    return wide > NOTICE_WIDE
end

local function send_notices()
    if #notices > 0 and clock >= notice_at then
        notice_at = clock + NOTICE_GAP
        local text = next_notice()
        UI.notify(text, { title = "Curbside", picture = two_lines(text) and tall_key or notice_key or icon_key })
    end
end

-- For a robbery: at once, and instead of whatever was still waiting to be shown.
local function shout(text)
    notices, notice_at = {}, 0
    tell(text)
    send_notices()
end

-- "How it works" (HoodRaticus): in general terms, without giving everything away. No odds: that not every buyer is honest
-- is only hinted at. Up to 250 letters each, because every letter is a drawing piece.
local HELP = {
    { "Buying a car", "Pick a car or motorcycle under New Cars. Free delivery comes the next morning and you pay when it arrives. Rush delivery "
        .. "costs a little extra and comes right away. Keep a garage space free, then request it from My Vehicles." },
    { "Used cars", "Used cars cost less, and the list changes every night. Check the miles, condition and title first. All are sold "
        .. "as is, so a cheap one can hide a surprise. Pay 'n' Spray can repair the damage." },
    { "Car dealerships", "Look for the car icons on the map. On the lot, get out and stand next to a car with a sale sticker or one "
        .. "in the showroom, then hold Y. The one you see stays there. Yours goes to your garage. Dealers take trade-ins, too." },
    { "Selling a car", "Cars you bought here, stolen cars you registered and a few story cars are under Sell a Car. Sell With A Click pays at once. A "
        .. "private buyer pays more, but takes a while to turn up. The lower your price, the sooner they call. See My Listings." },
    { "Meeting a buyer", "Drive the car to the spot on your map and hand it over there. Crash on the way and they pay less. Read "
        .. "about the buyer in My Listings first. Not everyone is as nice as they sound, and some check the title." },
    { "Selling stolen cars", "Register a stolen car at Pay 'n' Spray to sell it here. An honest ad brings in what a stolen car is "
        .. "worth. Want more? Lying about the title could pay off. But if your buyer catches you, it can end badly, and that lie "
        .. "won't work again." },
    { "GPS tracker", "You can fit a tracker to a car under Sell a Car. If that car ever gets stolen, the tracker helps you find it. "
        .. "The advanced one costs more, but rarely fails. Then it is up to you to get it back." },
    { "Wrecks and saves", "Hard crashes stay in a car's history and lower its price, even after a repair. Orders, listings and "
        .. "history are part of your story save, so an older save brings back the older ones." },
}
local HELP_WAIT = 20 -- seconds after a load, so it doesn't get lost among the game's own notices

-- A full page of text, for when the store is open anyway.
local function explain(text)
    say(text)
    cfg.alert({ title = "Curbside", body = text, hints = { { "A", "OK" } }, background = false })
end

local function commas(n)
    local s = string.format("%d", n)
    while true do
        local more
        s, more = string.gsub(s, "^(%d+)(%d%d%d)", "%1,%2")
        if more == 0 then
            return s
        end
    end
end

local function money(n)
    return "$" .. commas(n)
end

-- The button hints. The phone has its own in the bottom right corner, so ours go on the
-- left, and they name keys when the keyboard is in use.
local kit_hints = UI.parts.hints
UI.parts.hints = function(list)
    local H, Draw = UI.look.hints, UI.draw
    local on_page = list[1] ~= nil and list[1][2] == "Select"
    local x, y = on_page and 33 or UI.look.alert.x, 905
    -- The game passes many keys on as controller buttons too, so the kit takes a new key for a controller.
    -- "Cancel B" would then make people press the B key.
    if (cfg.wait ~= nil or clock < cfg.typed) and type(UI.input.set_device) == "function" then
        UI.input.set_device("keyboard")
    end
    if UI.input.device() == "pad" then
        local shown = {}
        for i, hint in ipairs(list) do
            shown[i] = { hint[1], cfg.words and cfg.upper(cfg.t(hint[2])) or hint[2], hint[3] }
        end
        return kit_hints(shown, x + 480, y)
    end
    local size = Draw.cap_size(H.cap, "heavy")
    for _, hint in ipairs(list) do
        for i, word in ipairs({ UI.input.name(hint[1]), cfg.t(tostring(hint[2])) }) do
            word = cfg.upper(word)
            Draw.text(word, x, y, { size = size, face = "heavy", capline = true, tracking = H.tracking,
                color = i == 1 and { 170, 170, 175, 1 } or UI.look.colors.text })
            x = x + Draw.measure(word, size, "heavy", H.tracking) + (i == 1 and 10 or 34)
        end
    end
    return x
end
local kit_rows = UI.look.pause.max_rows
UI.look.pause.max_rows = function(home)
    return math.min(ROWS, kit_rows(home))
end

local function ask(kind, text)
    waiting = kind
    waiting_until = clock + (kind == "deal" and DEAL_TIME or ANSWER_TIME)
    vise.events.emit("dealership7.ask", text)
end

-- While the store is up, VISE is told so, and the phone doesn't turn its pages.
local function claim(on)
    local p = phone()
    if on == claimed or not (p and tile and type(p.overlay_set) == "function") then
        return
    end
    claimed = on
    pcall(p.overlay_set, tile, on, "Curbside")
end

-- ---- the book: orders and used cars, kept inside the story save ----

local function read_book(text)
    book = empty_book()
    for line in string.gmatch(text or "", "[^\n]+") do
        local f = {}
        for part in string.gmatch(line, "[^;]+") do
            table.insert(f, part)
        end
        if f[1] == "C" and f[4] then
            table.insert(book.cars, { item = f[2], listing = f[3], worn = tonumber(f[4]) or 0 })
        elseif f[1] == "O" and f[4] and tonumber(f[2]) then
            table.insert(book.orders, { day = tonumber(f[2]), line = f[3], name = f[4], retry = 0 })
        elseif f[1] == "G" and f[2] then
            book.gone[f[2]] = true
        elseif f[1] == "A" and f[6] and tonumber(f[3]) and tonumber(f[4]) and tonumber(f[5]) then
            table.insert(book.ads, { item = f[2], ask = tonumber(f[3]), claims = tonumber(f[4]),
                left = tonumber(f[5]), name = f[6], cash = tonumber(f[7]) })
            local a, full = book.ads[#book.ads], tonumber(f[11]) or 0
            if BUYERS[tonumber(f[8])] and tonumber(f[9]) and tonumber(f[10]) then
                a.kind, a.seed, a.talk = tonumber(f[8]), tonumber(f[9]), tonumber(f[10])
                if a.seed and not table.find(cfg.met, cfg.surname(a)) then -- waiting since the last time: counts as met too
                    table.insert(cfg.met, cfg.surname(a))
                end
                if full > a.ask then
                    a.full, a.was = full, full
                end
            end
        elseif f[1] == "W" and tonumber(f[3]) then
            table.insert(book.wrecks, { item = f[2], count = tonumber(f[3]) })
        elseif f[1] == "Y" and tonumber(f[3]) then -- 1: stolen off the street, 2: a buyer caught the lie, 3: both
            table.insert(book.titles, { item = f[2], is = tonumber(f[3]) })
        elseif f[1] == "U" and tonumber(f[3]) and tonumber(f[4]) and tonumber(f[5]) then -- its upgrades, see dealership7.extras
            table.insert(book.extras, { item = f[2], body = tonumber(f[3]), had = tonumber(f[4]), n = tonumber(f[5]), parts = f[6] or "" })
        elseif f[1] == "Q" and tonumber(f[3]) then -- what a car a robber took had on it when it was registered
            for _, t in ipairs(book.thefts) do
                if t.slot == tonumber(f[2]) then
                    t.had, t.had_parts = tonumber(f[3]), f[4] or ""
                end
            end
        elseif f[1] == "L" and tonumber(f[3]) and tonumber(f[4]) then -- an ad that lies. Apart from its line, so 1.1 can still read that
            for _, a in ipairs(book.ads) do
                if a.item == f[2] then
                    a.lie, a.low = tonumber(f[3]), tonumber(f[4])
                end
            end
        elseif f[1] == "Z" and tonumber(f[3]) then -- the title of a car a robber took
            for _, t in ipairs(book.thefts) do
                if t.slot == tonumber(f[2]) then
                    t.title = tonumber(f[3])
                end
            end
        elseif f[1] == "S" and f[2] then
            table.insert(book.looks, { item = f[2], now = f[3] })
        elseif f[1] == "H" then -- 2: the hint about stolen cars was shown too
            book.helped, book.hinted = true, book.hinted or f[2] == "2"
        elseif f[1] == "P" and f[2] then
            book.gps[f[2]] = f[3] == "2" and 2 or 1
        elseif f[1] == "D" and f[3] and tonumber(f[2]) then
            table.insert(book.dress, { slot = tonumber(f[2]), item = f[3] })
        elseif f[1] == "T" and f[14] then
            local n = {}
            for i, name in ipairs({ "slot", "state", "left", "luck", "face", "friend", "cash", "wrecks", "worn" }) do
                n[name] = tonumber(f[i + 1])
            end
            if n.slot and n.state and n.left and n.luck and n.face and n.friend and n.cash and n.wrecks and n.worn then
                n.item, n.id, n.model, n.name = f[11], f[12], f[13], f[14]
                n.listing = f[15] -- only for a car that was bought used
                n.guns = 0 -- as in 1.0, unless a line below says otherwise
                n.retry, n.ready = clock + AFTER_LOAD, true
                table.insert(book.thefts, n)
            end
        elseif f[1] == "K" and f[3] then -- what the robbers of a stolen car carry. Apart from its line, so 1.0 can still read that
            local slot, guns = tonumber(f[2]), tonumber(f[3])
            for _, t in ipairs(book.thefts) do
                if t.slot == slot and guns and cfg.weapons[guns % 16] and cfg.weapons[guns // 16] then
                    t.guns = guns
                    local third = tonumber(f[4]) -- a third one, which 1.2 doesn't know and leaves out
                    t.third = t.friend == 1 and cfg.weapons[third or -1] and third or nil
                end
            end
        end
    end
end

-- How a stolen car looked is too long for the book, so each has a place of its own in the save.
local function save_parts(entry)
    if entry.parts and not entry.written then
        local ok, done = pcall(vise.gameui.save_set, BOOK .. PARTS_BOOK .. entry.slot, book_seen, entry.parts)
        entry.written = ok and done == true
        if not entry.written then
            say("could not save how the stolen car looked")
        end
    end
end

local function load_parts(entry)
    local ok, seen, text = pcall(vise.gameui.save_get, BOOK .. PARTS_BOOK .. entry.slot)
    entry.parts = ok and seen == book_seen and type(text) == "string" and string.match(text, "^%x+$") or ""
    entry.written = true
end

local function write_book()
    book_dirty = false
    while #book.cars > CARS_KEPT do
        table.remove(book.cars, 1)
    end
    while #book.wrecks > WRECKS_KEPT do
        table.remove(book.wrecks, 1)
    end
    while #book.titles > CARS_KEPT do
        table.remove(book.titles, 1)
    end
    while #book.extras > CARS_KEPT do
        table.remove(book.extras, 1)
    end
    while #book.looks > LOOKS_KEPT do
        table.remove(book.looks, 1)
    end
    local out = {}
    if book.helped then
        table.insert(out, book.hinted and "H;2" or "H;1")
    end
    for _, c in ipairs(book.cars) do
        table.insert(out, "C;" .. c.item .. ";" .. c.listing .. ";" .. c.worn)
    end
    for _, o in ipairs(book.orders) do
        table.insert(out, string.format("O;%d;%s;%s", o.day, o.line, o.name))
    end
    for _, a in ipairs(book.ads) do
        table.insert(out, string.format("A;%s;%d;%d;%d;%s", a.item, a.ask, a.claims, math.max(0, math.ceil(a.left)), a.name)
            .. (a.cash and ";" .. a.cash or "")
            .. (a.cash and a.kind and string.format(";%d;%d;%d;%d", a.kind, a.seed, a.talk, a.full or 0) or ""))
        if a.lie then
            table.insert(out, string.format("L;%s;%d;%d", a.item, a.lie, a.low))
        end
    end
    for _, w in ipairs(book.wrecks) do
        table.insert(out, "W;" .. w.item .. ";" .. w.count)
    end
    for _, t in ipairs(book.titles) do
        table.insert(out, "Y;" .. t.item .. ";" .. t.is)
    end
    for _, u in ipairs(book.extras) do
        table.insert(out, string.format("U;%s;%d;%d;%d;%s", u.item, u.body, u.had, u.n, u.parts))
    end
    for _, l in ipairs(book.looks) do
        table.insert(out, "S;" .. l.item .. (l.now and ";" .. l.now or ""))
    end
    for listing in pairs(book.gone) do
        table.insert(out, "G;" .. listing)
    end
    for item, which in pairs(book.gps) do
        table.insert(out, "P;" .. item .. (which == 2 and ";2" or "")) -- 1.2 and older read only the item
    end
    for _, d in ipairs(book.dress) do
        save_parts(d)
        table.insert(out, "D;" .. d.slot .. ";" .. d.item)
    end
    for _, t in ipairs(book.thefts) do
        save_parts(t)
        table.insert(out, string.format("T;%d;%d;%d;%d;%d;%d;%d;%d;%d;%s;%s;%s;%s", t.slot, t.state, math.max(0, math.ceil(t.left)),
            t.luck, t.face, t.friend, t.cash, t.wrecks, t.worn, t.item, t.id, t.model, t.name) .. (t.listing and ";" .. t.listing or ""))
        if t.guns ~= 0 or t.third then
            table.insert(out, "K;" .. t.slot .. ";" .. t.guns .. (t.third and ";" .. t.third or ""))
        end
        if t.title then
            table.insert(out, "Z;" .. t.slot .. ";" .. t.title)
        end
        if t.had then
            table.insert(out, string.format("Q;%d;%d;%s", t.slot, t.had, t.had_parts))
        end
    end
    local ok, done, why = pcall(vise.gameui.save_set, BOOK, book_seen, table.concat(out, "\n"))
    if not (ok and done) then
        say("could not write to the save data: " .. tostring(ok and why or done))
    end
    return ok and done == true
end

-- ---- upgrades from the mod shop (HoodRaticus): they raise what a car brings. The plugin reads them, see upgrades.h ----

-- As the plugin sends them: kind, level, what it costs in the shop. Bodywork is one sum.
cfg.upgrades = { "Engine stage ", "Transmission ", "Nitrous", "Turbo", "Supercharger", "Air intake", "Suspension kit", "Drivetrain", "Bodywork" }
cfg.upgrade_lines = 6 -- with a heading and the total that makes 8 rows

function cfg.unpack_upgrades(text)
    local all = {}
    for kind, level, price in string.gmatch(text or "", "(%d+):(%d+):(%d+)") do
        kind, level, price = tonumber(kind), tonumber(level), tonumber(price)
        if cfg.upgrades[kind] then
            table.insert(all, { kind = kind, name = cfg.upgrades[kind] .. (level > 0 and level or ""), price = price,
                dealer = price * (kind == 9 and 25 or 50) // 100, buyer = price * (kind == 9 and 35 or 65) // 100 })
        end
    end
    table.sort(all, function(a, b)
        return a.kind < b.kind or a.kind == b.kind and a.name < b.name
    end)
    while #all > cfg.upgrade_lines do -- does not happen with what the game sells today
        local last, before = table.remove(all), all[#all - 1]
        before.name = "Other upgrades"
        for _, sum in ipairs({ "price", "dealer", "buyer" }) do
            before[sum] = before[sum] + last[sum]
        end
    end
    return all
end

-- What each upgrade brings, and all of them together. Left the dealer, right a private buyer.
function cfg.upgrades_page(from, name, car)
    local rows, dealer, buyer = { UI.info("Adds", "Dealer / private buyer") }, 0, 0
    for _, u in ipairs(cfg.unpack_upgrades(car[15])) do
        table.insert(rows, UI.info(u.name, money(u.dealer) .. " / " .. money(u.buyer)))
        dealer, buyer = dealer + u.dealer, buyer + u.buyer
    end
    table.insert(rows, UI.info("Total", money(dealer) .. " / " .. money(buyer)))
    local page = menu("Upgrades", rows, { footer = name })
    page.parent = from
    UI.replace(from, page)
end

-- A used car that is a special edition. text: as above.
function cfg.edition_name(text)
    local all = cfg.unpack_upgrades(text)
    return all[1] and (all[1].kind < 9 and "Tuned" or "Custom body") or nil
end

function cfg.edition_page(from, name, text)
    local rows, sum = { UI.info("Comes with", "New in the shop") }, 0
    for _, u in ipairs(cfg.unpack_upgrades(text)) do
        table.insert(rows, UI.info(u.name, money(u.price)))
        sum = sum + u.price
    end
    table.insert(rows, UI.info("Total", money(sum)))
    local page = menu(cfg.edition_name(text), rows, { footer = name })
    page.parent = from
    UI.replace(from, page)
end

function cfg.tell_extras(u)
    vise.events.emit("dealership7.ask", string.format("extra|%s|%d|%d|%d|%s", u.item, u.body, u.had, u.n, u.parts))
end

function cfg.drop_extras(item)
    for i, u in ipairs(book.extras) do
        if u.item == item then
            book_dirty = true
            return table.remove(book.extras, i)
        end
    end
    return nil
end

-- What is on a car of yours changed. body, had: dollars of bodywork now, and when it was registered. parts: the other upgrades,
-- 8 letters each, first the n of now and then those of when it was registered.
vise.events.on("dealership7.extras", function(u)
    if type(u) ~= "table" or type(u.item) ~= "string" or type(u.parts) ~= "string" or not string.match(u.parts, "^%x*$")
        or not (tonumber(u.body) and tonumber(u.had) and tonumber(u.n)) or not book_ok then
        return
    end
    cfg.drop_extras(u.item)
    if u.body > 0 or u.had > 0 or u.parts ~= "" then
        table.insert(book.extras, { item = u.item, body = u.body, had = u.had, n = u.n, parts = u.parts })
    end
    book_dirty = true
end)

-- The plugin forgets everything when the game closes, so it is told after each load.
local function teach_plugin()
    vise.events.emit("dealership7.ask", "forget")
    for _, l in ipairs(book.looks) do
        vise.events.emit("dealership7.ask", "look|" .. l.item .. "|1" .. (l.now and "|" .. l.now or ""))
    end
    for _, c in ipairs(book.cars) do
        vise.events.emit("dealership7.ask", string.format("car|%s|%s|%d", c.item, c.listing, c.worn))
    end
    for _, w in ipairs(book.wrecks) do
        vise.events.emit("dealership7.ask", string.format("wreck|%s|%d", w.item, w.count))
    end
    for _, t in ipairs(book.titles) do
        vise.events.emit("dealership7.ask", "title|" .. t.item .. "|" .. t.is)
    end
    for _, d in ipairs(book.dress) do
        vise.events.emit("dealership7.ask", "dress|" .. d.item .. "|" .. d.parts)
    end
    for _, u in ipairs(book.extras) do
        cfg.tell_extras(u)
    end
end

-- What is wrong with a car's title, as in the book: 0 nothing we know of.
function cfg.title(item)
    for _, t in ipairs(book.titles) do
        if t.item == item then
            return t.is
        end
    end
    return 0
end

function cfg.set_title(item, is)
    for i, t in ipairs(book.titles) do
        if t.item == item then
            table.remove(book.titles, i)
            break
        end
    end
    table.insert(book.titles, { item = item, is = is })
    book_dirty = true
    vise.events.emit("dealership7.ask", "title|" .. item .. "|" .. is)
end

-- The car no longer has to become or stay the standard version.
local function drop_look(item)
    for i, waits in ipairs(book.looks) do
        if waits.item == item then
            table.remove(book.looks, i)
            book_dirty = true
            return true
        end
    end
    return false
end

-- The dealers that sell, on the game's map (HoodRaticus): on the pause map always, on the minimap only when close by. Keep the
-- names as in dealers.h. The game is only asked after a save was loaded and on arriving at a dealer, not while idle.
local pins = { ids = {}, words = {}, due = {}, tries = 0, again = 0, list = {
    { "Marlin Motors", -1646, -1745 },
    { "Sunrise Premium Autos", -1638, -1788 },
    { "Southside Ubermacht", -1625, -1877 },
    { "Sell With A Click", -1600, -1912 },
    { "Status Auto Imports", -590, 1451 },
    { "Gallivanter", -1590, -2325 },
    { "Southside Vapid", -1960, -2335 },
    { "Fontana Motorsports", -6342, 285 },
    { "Vice City Karin", -1598, -2198 },
    { "Coil", -169, 2134 },
    { "Leonida Auto World", -2662, 817 },
} }

-- Our row on the pause map and the look of the markers. true once that worked.
-- Our row in the list next to the map. It says so when the icons are switched off (HoodRaticus).
function pins.name_row()
    local m = type(vise.gameui) == "table" and vise.gameui.map or nil
    local label = cfg.icons and "Curbside" or cfg.t("Curbside: off in Settings")
    if pins.label == label or type(m) ~= "table" or type(m.row_add) ~= "function" then
        return
    end
    -- The same name again: VISE gives the same row, with the new words.
    local made, row, no = pcall(m.row_add, "curbside", { label = label, image = ICON })
    if made and type(row) == "number" then
        if pins.row ~= nil and type(m.row_remove) == "function" then
            pcall(m.row_remove, pins.row) -- the hold from the time before. Ours stays
        end
        pins.row, pins.label = row, label
    else -- at most 7 rows for all mods: then they are listed with the safehouses
        say("map: no row of our own: " .. string.sub(tostring(made and no or row), 1, 120))
    end
end
function pins.ready()
    if pins.style ~= nil then
        return true
    end
    local g = vise.gameui
    local m = type(g) == "table" and g.map or nil
    if type(m) ~= "table" or type(m.style_add) ~= "function" or type(m.sprite_add) ~= "function" or pins.tries >= 5 then
        return false
    end
    pins.tries = pins.tries + 1
    local ok, sprite, why = pcall(m.sprite_add, "curbside_dealer", { image = "curbside_map.png", shape = "circle", fit = "cover" })
    if not ok or type(sprite) ~= "number" then
        say("map: no picture for the dealers: " .. string.sub(tostring(ok and why or sprite), 1, 120))
        return false
    end
    pins.name_row()
    -- Without a parent the markers only show once our row is picked (1.28). This one is the stock safehouse look.
    for _, size in ipairs({ 0.85, 1 }) do
        local done, style, no = pcall(m.style_add, "curbside_dealer", { parent = 0xFA79D23F, sprite = sprite, category = pins.row, size = size })
        if done and type(style) == "number" then
            pins.style = style
            return true
        end
        say("map: no marker of size " .. size .. ": " .. string.sub(tostring(done and no or style), 1, 120))
    end
    return false
end

-- Puts up the markers that are not there (any more).
function pins.place()
    if not cfg.icons then
        pins.name_row()
        return false
    end
    if not pins.ready() then
        return pins.style == nil and pins.tries < 5
    end
    pins.name_row()
    local call, made, failed = vise.native.call, 0, nil
    for i, p in ipairs(pins.list) do
        local there = false
        if pins.ids[i] then
            local ok, x, y = pcall(call, "MAP::GET_BLIP_COORDS", "i32->v3", pins.ids[i])
            -- 0, 0 once it is gone. Another place: the game gave the number to a marker that is not ours.
            there = not ok or type(x) ~= "number" or (math.abs(x - p[2]) < 2 and math.abs(y - p[3]) < 2)
        end
        if not there then
            pins.ids[i] = nil
            local ok, id = pcall(call, "MAP::BLIP_ADD_FOR_COORDS", "u32,v3->i32", pins.style, p[2], p[3], 5)
            if ok and type(id) == "number" and id ~= 0 then
                pins.ids[i] = id
                made = made + 1
                pcall(call, "MAP::BLIP_ADD_MODIFIER", "i32,u32->b", id, vise.joaat("blip_modifier_short_range"))
                if pins.words[i] == nil and type(vise.gameui.text_key) == "function" then
                    local got, key = pcall(vise.gameui.text_key, p[1])
                    pins.words[i] = got and type(key) == "number" and key or nil
                end
                if pins.words[i] then
                    pcall(call, "MAP::_BLIP_SET_TEXT_BY_HASH", "i32,u32->", id, pins.words[i])
                end
            else
                failed = ok and "the game made none" or tostring(id)
            end
        end
    end
    if made > 0 or failed then
        say("map: " .. made .. " of " .. #pins.list .. " dealers marked" .. (failed and ", " .. string.sub(failed, 1, 100) or ""))
    end
    return failed ~= nil
end

-- Our own marks for a buyer or a stolen car. The game calls them all "Objective".
function pins.name(id, words)
    if type(id) ~= "number" or id == 0 or type(vise.gameui) ~= "table" or type(vise.gameui.text_key) ~= "function" then
        return
    end
    words = cfg.t(words)
    if pins.words[words] == nil then -- each text once
        local got, key = pcall(vise.gameui.text_key, words)
        pins.words[words] = got and type(key) == "number" and key or nil
    end
    if pins.words[words] then
        pcall(vise.native.call, "MAP::_BLIP_SET_TEXT_BY_HASH", "i32,u32->", id, pins.words[words])
    end
end

function pins.watch()
    if pins.due[1] and clock >= pins.due[1] then
        table.remove(pins.due, 1)
        if pins.place() and #pins.due == 0 and pins.again < 5 then
            pins.again = pins.again + 1
            pins.due[1] = clock + 10
        end
    end
end

-- A save was loaded: the game may drop the markers now or a bit later.
function pins.loaded()
    pins.due, pins.again = { clock + 8, clock + 40 }, 0
end

-- REMOVE_BLIP takes the address of the number.
function pins.remove()
    for i, id in pairs(pins.ids) do
        pcall(function()
            local b = buffer.create(4)
            buffer.writei32(b, 0, id)
            vise.native.call("MAP::REMOVE_BLIP", "buf->", b)
        end)
        pins.ids[i] = nil
    end
end

local function check_book()
    book_check = clock + BOOK_CHECK
    local g = vise.gameui
    if type(g) ~= "table" or type(g.save_get) ~= "function" then
        return
    end
    local ok, seen, text, why = pcall(g.save_get, BOOK)
    if not ok or type(seen) ~= "number" or seen == book_seen then
        return
    end
    book_seen = seen
    pins.loaded()
    book_ok = why ~= "not_read"
    book_dirty = false
    meeting, robbed = nil, nil
    cfg.back = nil
    notices = {} -- they were about the other save
    read_book(text)
    for _, list in ipairs({ book.thefts, book.dress }) do
        for _, entry in ipairs(list) do
            load_parts(entry)
        end
    end
    say(book_ok and string.format("save data read: %d orders, %d used cars, %d with wrecks, %d for sale",
        #book.orders, #book.cars, #book.wrecks, #book.ads)
        or "this save's data could not be read, so no orders or used cars")
    help_at = clock + HELP_WAIT
    cfg.street_until = 0
    teach_plugin()
end

-- "used|day|slot|price" becomes day and slot as one number, the way the plugin wants it. The slot of a used car at
-- one of the game's dealerships is long, and goes in front.
local function listing_of(line)
    local day, slot = string.match(line, "^used|(%d+)|(%d+)|")
    if day == nil then
        day, slot = string.match(line, "^lotswap|%x+|%x+|%d+|(%d+)|(%d+)|") -- one of yours traded in for it
    end
    return day and (#slot == 1 and day .. slot or slot .. string.format("%06d9", tonumber(day)))
end

local function send_deal(line, name, order, ad, theft)
    if order == nil and listing_of(line) then
        book.gone[listing_of(line)] = true
        write_book()
    end
    say("asking: " .. line)
    deal = { line = line, name = name, order = order, ad = ad, theft = theft, seen = book_seen }
    ask("deal", line)
end

local function place_order(line, name, day)
    table.insert(book.orders, { day = day, line = line, name = name, retry = 0 })
    local listing = listing_of(line)
    if listing then
        book.gone[listing] = true
    end
    -- A full page opened right after the store closes is not seen, so these are notices.
    if write_book() then
        tell("Ordered: " .. name .. ". It comes tomorrow after " .. OPENING_HOUR .. " AM. You pay when it arrives. Keep a garage space free.", line)
    else
        table.remove(book.orders)
        if listing then
            book.gone[listing] = nil
        end
        tell("Your save can't be written now. The order was not placed.")
    end
end

-- The same day number the plugin uses.
local function game_day()
    local function part(name)
        local ok, n = pcall(vise.native.call, "CLOCK::GET_CLOCK_" .. name, "->i32")
        return ok and type(n) == "number" and n or nil
    end
    local y, m, d, h = part("YEAR"), part("MONTH"), part("DAY_OF_MONTH"), part("HOURS")
    if y and m and d and h then
        return y * 372 + m * 31 + d, h
    end
    return nil, nil
end

-- Looks at the date only while something is on order.
local function watch_orders()
    if #book.orders == 0 or waiting ~= nil or UI.busy() or clock < order_check then
        return
    end
    order_check = clock + ORDER_CHECK
    local day, hour = game_day()
    if day == nil then
        return
    end
    for i, o in ipairs(book.orders) do
        if day > o.day + ORDER_LIFE then
            table.remove(book.orders, i)
            write_book()
            tell("Order cancelled: " .. o.name .. ". Nothing was charged.")
            return
        end
        if clock >= o.retry and (day > o.day + 1 or (day > o.day and hour >= OPENING_HOUR)) then
            -- Off the book first. If the game saves in the middle, you can lose an order,
            -- which costs nothing, but never pay twice.
            table.remove(book.orders, i)
            if write_book() then
                send_deal(o.line, o.name, o)
            else
                o.retry = clock + ORDER_RETRY
                table.insert(book.orders, i, o)
            end
            return
        end
    end
end

-- New used cars come at midnight, but a dealer only says so when it opens (HoodRaticus). Only after one was bought: the date
-- is looked at while the book holds a sold listing. Who opened the store meanwhile has seen the new list already.
function cfg.watch_restock()
    if next(book.gone) == nil or not book_ok or waiting ~= nil or robbed ~= nil or UI.busy() or clock < (cfg.restock_check or 0) then
        return
    end
    cfg.restock_check = clock + 2 * ORDER_CHECK
    local day, hour = game_day()
    if day == nil then
        return
    end
    local due = false
    for listing in pairs(book.gone) do
        local on = tonumber(string.sub(listing, -7, -2)) -- the day has six digits, see listing_of
        due = due or on ~= nil and (day > on + 1 or day > on and hour >= OPENING_HOUR)
    end
    if due then
        for listing in pairs(book.gone) do
            if tonumber(string.sub(listing, -7, -2)) ~= day then
                book.gone[listing] = nil
            end
        end
        book_dirty = true
        tell("Curbside is open. New used cars are in.", "restock")
    end
end

-- ---- ads: cars waiting for a private buyer ----

local function meets(a)
    return a.claims < NO_MEETING
end

local function wait_time(pace)
    return (AD_WAIT[1] + math.random() * (AD_WAIT[2] - AD_WAIT[1])) * pace * cfg.paces[cfg.speed]
end

local function ad_for(item)
    for i, a in ipairs(book.ads) do
        if a.item == item then
            return a, i
        end
    end
    return nil, nil
end

local function drop_ad(item)
    local a, i = ad_for(item)
    if meeting == item then
        meeting = nil
        vise.events.emit("dealership7.ask", "unmeet")
    end
    if a then
        table.remove(book.ads, i)
        book_dirty = true
        hush(item, true)
    end
    return a
end

-- Always the same number below n for the same buyer and question.
local function about(a, question, n)
    return (a.seed * 7919 + question * 104729 + a.seed * question * 31) % 9973 % n
end

function cfg.surname(a)
    return SURNAMES[1 + about(a, 8, #SURNAMES)]
end

-- The last names used lately, so that none comes back soon (HoodRaticus). Forgotten when the game closes.
cfg.met = {}

-- Who is it? How sketchy they are is never said, only hinted at.
local function meet_somebody(a)
    local roll, kind = math.random(), HONEST
    if roll < BUYERS[SKETCHY].share then
        kind = SKETCHY
    elseif roll < BUYERS[SKETCHY].share + BUYERS[HAGGLER].share then
        kind = HAGGLER
    end
    a.kind, a.seed, a.talk = kind, math.random(1, 9999), 0
    for _ = 1, 20 do
        if not table.find(cfg.met, cfg.surname(a)) then
            break
        end
        a.seed = math.random(1, 9999)
    end
    table.insert(cfg.met, cfg.surname(a))
    if #cfg.met > 60 then
        table.remove(cfg.met, 1)
    end
    a.cash = math.random() < BUYERS[kind].cash and 1 or 0
end

-- What My Listings shows about a buyer.
local function profile(a)
    local signs = {}
    for i = 1, 3 do
        signs[i] = about(a, i, 100) < BUYERS[a.kind].sign
    end
    if a.kind == SKETCHY and a.cash ~= 1 and not (signs[1] or signs[2] or signs[3]) and about(a, 4, 100) >= NO_SIGN then
        signs[1 + about(a, 5, 3)] = true
    end
    local stars = (a.kind == SKETCHY and 30 or 38) + about(a, 6, 13)
    local first = 1 + about(a, 7, #INITIALS)
    local words = signs[3] and ODD_WORDS or NICE_WORDS
    return {
        name = string.sub(INITIALS, first, first) .. ". " .. cfg.surname(a),
        reviews = signs[1] and "None" or string.format("%d.%d stars, %d reviews", math.floor(stars / 10), stars % 10, 3 + about(a, 9, 60)),
        account = signs[2] and "Made this week" or 2 + about(a, 10, 7) .. " years old",
        words = words[1 + about(a, 11, #words)],
    }
end

-- What this buyer does about a lie in the ad: nil doesn't notice, "rob", "take" it anyway, "offer" less or "walk" away.
-- One who came to rob you doesn't look at papers. Settled with the buyer, like everything about them.
function cfg.noticed(a)
    if not a.lie or a.seed == nil or a.kind == SKETCHY and about(a, 12, 100) < cfg.odds[cfg.rob] or about(a, 14, 100) >= a.lie then
        return nil
    end
    local n, robs = about(a, 15, 100), cfg.notice_robs[cfg.rob]
    return n < robs and "rob" or n < robs + cfg.notice_takes and "take" or about(a, 16, 100) < cfg.notice_offers and "offer" or "walk"
end

-- Settled the moment the buyer turns up, so asking again or loading the save changes nothing.
local function is_robber(a)
    return a.kind == SKETCHY and about(a, 12, 100) < cfg.odds[cfg.rob] or cfg.noticed(a) == "rob"
end

-- The buyer looked at the papers. From then on nobody believes a clean title of this car. Returns true if that
-- changed the deal.
function cfg.unmask(a)
    local does = cfg.noticed(a)
    if does == nil then
        return false
    end
    a.talk = 1
    book_dirty = true
    hush(a.item)
    say("the buyer noticed the lie about the title: " .. does)
    if does == "rob" then
        tell("\"Nice ride. Where did you get it?\"", a.item)
        return false
    elseif does == "take" then
        tell("\"That title is fake. I don't care.\"", a.item)
        return false
    end
    local old = cfg.title(a.item)
    cfg.set_title(a.item, old >= 2 and old or old + 2)
    a.claims = a.claims - a.claims % (CLEAN_TITLE * 2)
    local low = math.min(a.low, a.ask)
    a.lie, a.low = nil, nil
    if does == "walk" then
        for i, other in ipairs(book.ads) do
            if other == a then
                table.remove(book.ads, i)
                break
            end
        end
        if meeting == a.item then
            meeting = nil
            vise.events.emit("dealership7.ask", "unmeet")
        end
        hush(a.item, true)
        tell("\"This title is fake!\" Your buyer walks off.")
        tell("Your ad is down. List it again, without the lie.")
        return true
    end
    a.was, a.full, a.ask, a.talk = a.was or a.ask, nil, low, 2
    tell("\"Fake title! I'm only gonna pay " .. money(low) .. ".\"", a.item)
    tell("Take it or keep the car. See My Listings.", a.item)
    return true
end

-- n: 0 to 99
function cfg.weapon(n)
    for i = 0, #cfg.weapons do
        n = n - cfg.weapons[i].share
        if n < 0 then
            return i
        end
    end
    return 0
end

-- Settled with the buyer as well. For tests: the next one in the list.
function cfg.robber_weapon(a)
    if not TESTING then
        return cfg.weapon(about(a, 13, 100))
    end
    local w = cfg.test_order[cfg.tested % #cfg.test_order + 1]
    cfg.tested = cfg.tested + 1
    say("test: robber " .. cfg.tested .. " carries " .. cfg.weapons[w][1])
    cfg.save()
    return w
end

-- Where this buyer wants to meet: 2 alley, 1 parking lot, 0 street. The plugin takes the next best if there is none.
local function meets_where(a)
    if a.seed == nil then -- an ad without a known buyer
        return 0
    end
    local b, luck = BUYERS[a.kind] or BUYERS[HONEST], about(a, 13, 100)
    return luck < b.alley and 2 or luck < b.alley + b.lot and 1 or 0
end

-- This buyer is history. The ad stays, at your own price if they only talked it down.
local function next_buyer(a)
    hush(a.item, true)
    if meeting == a.item then
        meeting = nil
        vise.events.emit("dealership7.ask", "unmeet")
    end
    a.ask = a.full or a.ask
    a.left, a.told, a.cash, a.was = wait_time(1), nil, nil, nil
    a.kind, a.seed, a.talk, a.full = nil, nil, nil, nil
    book_dirty = true
end

local function round50(n)
    return math.floor(n / 50) * 50
end

-- The buyer has seen the car. Some offer less now. Once per buyer. Returns true if it changed.
-- talk: 0 nothing said yet, 1 the buyer made up their mind, 2 you held out
local function talk_down(a)
    if a.kind == nil or a.talk ~= 0 then
        return false
    elseif cfg.noticed(a) then
        return cfg.unmask(a)
    end
    a.talk = 1
    book_dirty = true
    local b = BUYERS[a.kind]
    if a.was or math.random() >= b.low then -- after a crash they have named their price already
        return false
    end
    local offer = round50(a.ask * (1 - b.off[1] - math.random() * (b.off[2] - b.off[1])))
    if offer <= 0 or offer >= a.ask then
        return false
    end
    a.full, a.was, a.ask = a.ask, a.ask, offer
    say(string.format("the buyer offers %s for the %s, asked was %s", money(offer), a.name, money(a.full)))
    hush(a.item)
    tell("\"I'll give you " .. money(offer) .. ".\"", a.item)
    tell("Take it, hold out or send them away. See My Listings.", a.item)
    return true
end

local function hold_out(a)
    if a.full == nil or a.talk ~= 1 then
        return
    end
    local push, roll = BUYERS[a.kind].push, math.random()
    a.talk = 2
    book_dirty = true
    local halfway = round50((a.ask + a.full) / 2)
    hush(a.item)
    if roll < push[1] then
        a.ask, a.was, a.full = a.full, nil, nil
        tell("\"Fine. " .. money(a.ask) .. ".\"", a.item)
    elseif roll < push[1] + push[2] and halfway > a.ask then
        a.ask = halfway
        tell("\"" .. money(halfway) .. ". That's my last offer.\"", a.item)
    else
        next_buyer(a)
        tell("\"Forget it.\" Your buyer walks off.")
        tell("Your ad is still up.")
    end
end

-- Counts down, and sells when a buyer turns up. Only runs while something is for sale.
local function watch_ads(dt)
    if #book.ads == 0 or not book_ok then
        return
    end
    local counting = false
    for _, a in ipairs(book.ads) do
        if a.left > 0 then
            a.left = a.left - dt
            counting = true
        end
    end
    if counting and clock >= ad_save then
        ad_save = clock + AD_SAVE
        book_dirty = true
    end
    if waiting ~= nil or todo ~= nil or UI.busy() then
        return
    end
    for _, a in ipairs(book.ads) do
        if a.left <= 0 and not a.told then
            a.told = true
            book_dirty = true
            if meets(a) and a.cash == nil then
                meet_somebody(a)
            end
            hush(a.item)
            tell("A buyer wants your " .. a.name .. ".", a.item)
            tell(meets(a) and "Open My Listings to see who it is." or "Pull over, get out, open My Listings.", a.item)
        end
    end
end

-- The player hands the car to the buyer. The ad leaves the book first, like an order:
-- a save in the middle can lose the ad, but never sell the car twice.
-- pay: "cash" or "bank" at a meeting, nil without one.
local function hand_over(a, pay)
    local at = table.find(book.ads, a)
    if at == nil then
        return
    end
    table.remove(book.ads, at)
    hush(a.item, true)
    if write_book() then
        local rob = pay and is_robber(a)
        local weapon = rob and cfg.robber_weapon(a) or 0
        a.weapon = weapon
        local line = string.format("%s|%s|%d|%d", rob and "rob" or pay and "hand" or "quick", a.item, a.ask, a.claims)
        send_deal(line .. (pay == "cash" and "|1" or pay and "|0" or "")
            .. (rob and (math.random() < (cfg.weapons[weapon].knife and cfg.knife_fights or GUN_FIGHTS) and "|1|" or "|0|") .. weapon or ""), a.name, nil, a)
    else
        table.insert(book.ads, at, a)
        tell("Your save can't be written now. Try again in a moment.")
    end
end

-- The sale could not be finished. The buyer waits, unless the ad makes no sense any more.
local function mark_ad(d, text)
    if d.seen ~= book_seen then
        return
    end
    if string.find(text, "no longer yours", 1, true) or string.find(text, "out of date", 1, true)
        or string.find(text, "can't sell that car", 1, true) then
        tell("Your ad for the " .. d.name .. " is down: " .. text)
        return
    end
    table.insert(book.ads, d.ad)
    book_dirty = true
    tell(text)
end

-- The stolen car that is on the map now. One at a time.
local function hunted()
    for _, t in ipairs(book.thefts) do
        if t.state == FOUND then
            return t
        end
    end
    return nil
end

local function ask_meeting(a)
    if hunted() then -- one mark and one fight at a time
        tell("Get your stolen " .. hunted().name .. " back first, or give up on it in Stolen From You.")
        return
    end
    hush(a.item)
    if meeting ~= nil and meeting ~= a.item then
        hush(meeting, true)
    end
    say("meeting for the " .. a.name)
    ask("meet", "meet|" .. a.item .. "|" .. meets_where(a))
end

-- How a meeting goes, told by the plugin.
vise.events.on("dealership7.meet", function(m)
    if type(m) ~= "table" then
        return
    end
    if waiting == "meet" and (m.state == "set" or m.state == "none") then
        waiting = nil
    end
    if m.state == "none" then
        tell((string.gsub(tostring(m.text), "^FAIL ", "")))
        return
    end
    local a = ad_for(m.item)
    if a == nil or a.left > 0 then -- the ad went away in the meantime, or its buyer was turned down
        vise.events.emit("dealership7.ask", "unmeet")
        return
    end
    if m.state == "set" then
        meeting = m.item
        pins.name(m.mark, "Car buyer: " .. a.name)
        in_car, came_in = 0, 0
        hush(a.item)
        tell("Your meeting spot is on the map.", a.item)
        if m.text == "alley" then
            tell("Your buyer wants to meet in a back alley.", a.item)
        elseif m.text == "lot" then
            tell("Your buyer wants to meet in a parking lot.", a.item)
        elseif m.text == "garage" then
            tell("Your buyer is waiting in a parking garage.", a.item)
        end
        tell("Drive the " .. a.name .. " there.", a.item)
    elseif m.state == "floor" then
        hush(a.item)
        tell(m.text == "up" and "Your buyer is on a floor above you." or "Your buyer is on a floor below you.", a.item)
    elseif m.state == "here" then
        hush(a.item)
        tell("Your buyer is here. Pull over and get out. Then open Curbside.", a.item)
    elseif m.state == "hello" then
        talk_down(a)
    elseif m.state == "alone" then
        hush(a.item)
        tell("This is the spot. Pull over and get out. Then open Curbside.", a.item)
        if a.was then
            tell("The offer is now " .. money(a.ask) .. ".", a.item)
        end
    elseif m.state == "angry" then
        hush(a.item)
        tell("\"This isn't what you advertised.\"", a.item)
        tell("\"I'll give you " .. money(a.ask) .. ".\"", a.item)
    elseif m.state == "lost" then
        meeting = nil
        next_buyer(a)
        tell("Your buyer is gone. Waiting for another.", a.item)
    end
end)

local ALL_USED = { ["Sell With A Click"] = true, ["Leonida Auto World"] = true } -- names as in dealers.h

-- At one of the game's own dealerships. The plugin looks which car you stand at, and whether it is for sale (dealers.h).
vise.events.on("dealership7.dealer", function(d)
    if type(d) ~= "table" then
        return
    end
    offer = nil
    hush("car here")
    if d.state == "seen" then
        cfg.trade_told = false
        pins.due[1] = pins.due[1] or clock
        tell("Welcome to " .. d.name .. "." .. (d.sale and (ALL_USED[d.name] and " Stickered cars are for sale. All are used."
            or " Stickered and showroom cars are for sale.") or ""))
    elseif d.state == "car" and d.sale then
        offer = { id = d.id, name = d.car, price = d.number, held = -1, dealer = d.name }
        if type(d.mine) == "string" and ad_for(d.mine) == nil then
            offer.old = { item = d.mine, name = d.old, worth = d.worth, story = d.story == true, extra = tonumber(d.extra) }
        end
        if d.used then
            offer.line = string.format("used|%d|%d", d.day, d.slot)
            offer.used = { miles = d.miles, shown = d.shown, rebuilt = d.rebuilt }
        end
        say("at the dealer: " .. (d.used and "used " or "") .. d.car .. " for " .. money(d.number))
        if d.used and (not book_ok or book.gone[listing_of(offer.line .. "|")]) then
            offer = nil
            tell(book_ok and "You already bought this " .. d.car .. "." or "Used cars are not available on this save.", "car here")
        elseif offer.old and not cfg.trade_told then
            cfg.trade_told = true
            tell("You can trade in your ride here.", "car here")
        end
    elseif d.state == "car" then
        tell(d.number > 0 and d.car .. ": not for sale here." or "This car is not in our store.", "car here")
    end
end)

-- Two cars alike: which one is the player in? By the car itself, not its model.
vise.events.on("dealership7.ride", function(r)
    if type(r) ~= "table" or meeting == nil or r.item ~= meeting then
        return
    end
    local a, before = ad_for(meeting), came_in
    in_car = r.state
    if r.state ~= 0 then
        came_in = r.state
    end
    if a == nil then
        return
    elseif r.state == 1 and before ~= 1 then
        hush(a.item .. "+")
        tell("This is the right " .. a.name .. ".", a.item .. "+")
    elseif r.state == 2 and r.name == a.name then -- another car altogether needs no warning
        hush(a.item .. "+")
        tell("Wrong " .. a.name .. ".", a.item .. "+")
        tell("Your buyer wants the other one.", a.item .. "+")
    end
end)

local function right_car()
    if in_car == 1 then
        return "Yes, you're in it"
    elseif in_car == 2 then
        return "No, wrong car"
    end
    return came_in == 1 and "Yes, you came in it" or came_in == 2 and "No, wrong car" or "Get in to check"
end

-- ---- the store ----

local function open_store()
    if waiting == "deal" then
        tell("Still finishing your last deal. Try again in a moment.")
    elseif not UI.busy() and waiting == nil then
        check_book()
        ask("list", "list")
    end
end

-- Asks yes or no. On yes, everything closes and `run` is called.
local function confirm(title, body, yes_word, run)
    local heading, no_word = cfg.t(title), "Cancel"
    if cfg.words then
        heading, yes_word, no_word = cfg.upper(heading), cfg.upper(cfg.t(yes_word)), cfg.upper(cfg.t(no_word))
    end
    UI.confirm(heading, cfg.t(body), function(yes)
        if yes then
            todo = function()
                UI.close_all()
                run()
            end
        end
    end, { options = { yes_word, no_word }, background = false })
end

-- Who pays at once (HoodRaticus): one of the game's own dealers, whose sign says "Sell your car with one quick click". A stolen
-- car goes to a made-up place that doesn't ask. The words on the row, those before you sell, and those
-- under the picture while you are on the row.
function cfg.quick_buyer(title)
    if title == "Street" or title == "Stolen" then
        return "Sell to Five Finger Autos", "\"No title? No problem.\" Five Finger Autos pays ",
            "A shady online marketplace for cars. Yours is sold instantly."
    end
    return "Sell With A Click", "Sell With A Click pays ", "A used car dealer in Southside. Your car is sold instantly."
end

-- Before a car from the story is sold or listed (HoodRaticus's words).
function cfg.ask_story(car, run)
    local name = car[2]
    if car[11] then
        confirm("Did you steal this vehicle?", "Curbside didn't see you register the " .. name .. ", so it can't tell where it came from. "
            .. "If you got it from the story, you can't get it back. Do you really want to sell it?", "Yes, sell it", function()
                cfg.set_title(car[1], 1)
                run()
            end)
        return
    end
    confirm("Sell a story car?", "The " .. name .. " is a car that you received from the main story. Do you really want to sell it? "
        .. "You can't get it back.", "Yes, sell it", run)
end

-- ---- pictures of the cars, next to the menu (HoodRaticus) ----
-- The game's own picture of each model, from its own files: our ID=the picture's key. Made by
-- src/recorder/photo_keys.py. VISE holds 32 for all mods together, so only the last few stay loaded, and none once
-- the store is closed.

local PHOTO_KEYS = " "
    .. "aa3b9841=2A3AC67B27A789C6 318d0040=9C614C2015971B7C bb488490=D3BCC902CB930EAF 850eb5a6=095C97E7401F872A "
    .. "e74ad09b=83D3CBF4FFA1291A c806c320=FE40A7AF083690EC 65c5392b=1FB6CF299E47D033 0f4f6452=7DC19E9C1DA5E666 "
    .. "9f3dee85=8DCAF737BA1EEDC0 cda6a1a1=6029BA0BE491C80B b53451e9=8CC23F3C45D751E7 451f9125=69F4F05F23EC664E "
    .. "00a63ca2=79EF1F43E5408A71 616aad01=4881ACD5E4ACEA93 7a64f672=2DE631E4959BE9A1 9b4bfea3=5439E9F2B5569DD8 "
    .. "cac34113=5A87D86D145D8491 4f026032=E38F78E1196B2DAC a710eae3=7CEB31568D396F95 ed00efba=EE8EF9672B32FD39 "
    .. "866fc728=4682C9E7D535967D 57884951=0178AE3400F42223 29b6c8bc=810C508B1C19910C 3eeb5437=237635B1A097B72C "
    .. "207709b7=D10C3D2E29D30B1F 1339d759=E95EF90AFF3106AB 14e2857b=24C8E34264944C58 542676c6=18A79B369F4AF4C2 "
    .. "a4dbfa98=732303335C72C5E2 a4c91100=82AA28447AA0A0A7 2d22fa8d=A0A363CC859C0A55 0569912b=15655578517ED372 "
    .. "417b2ee2=59DC9EBD26985F11 6cce2d16=E5722A66ECB141C2 fc30a2a8=3853B5F5FE6869B9 91bd3041=EFA213C6724397FE "
    .. "d44cf553=1E3A594ACAA273E8 fb64cd11=6F7138C81E60BAA8 99ba31c6=94F22612F4BE79B4 cc038c12=C32CE95E31DAE025 "
    .. "909c7668=E7AF903CA0E4EFD6 d29f94cd=6AB445EFC00127D8 772f2378=2EEB79F92C815492 228f88c8=735985B517D3E3FB "
    .. "08e9d604=A42B01FF4E15C714 99d65c7a=0FDBDE65EA418F0C d5f56270=693066450F7F8F42 b11851f8=A1E49AC290DA8242 "
    .. "34f0c579=B5F0E151F2B431A2 3a96d083=8322CFB2342DF1D1 5c6db91f=67B9B9BA78F40DE7 f44e8ee3=6BAD6797E951930B "
    .. "3d3fa7d9=22253F26A934241B b355e4a7=6284BA226E5C3A29 8e8123fa=28A4D90CF4B05C12 ce469824=6B20EA5F297AE86E "
    .. "98653eb9=D73E4B47E6268620 4aa25307=1544FEB7DCBF72E0 8f56a9b6=B938D0064A2097AC ff93b502=376E3D8B79810991 "
    .. "8b205d2b=7C85024A25967E75 69f6929e=C66B22908D366F2C 8a88cb61=D1643B18325888D5 42a39b7a=F600D42783BD65D3 "
    .. "a0abd19c=E9103E5AB7B52195 3fb92c59=F1083BA4D35A48CC 07935274=0AC6EF210606F494 f0ed4bfc=4A794AF790CFCAE2 "
    .. "1c50690b=ACFB638E4EAE5BCF f58270e3=C1770B2C34D20BCC 7632b9c2=AE8BD287A5D6183D 0e4b5625=3BFB83CF9DF3214D "
    .. "87a27c3b=57E21AC6A764EA89 2ce8c1e0=6F33C427052E94DA 6f433a91=18EAA9CC84132056 8c1c772f=6FF6247219CC7612 "
    .. "294d2b94=DCBAC36969D2DE5A 7a0c9e46=FCB93D9E4BC7CA87 57f26216=4123C1146355777C 55ca9055=C58EEC78618DFB1C "
    .. "12b0604a=CEE835474B3FE2DC a6818353=F8AC2F42D43BF9ED ff4fb00a=20EA1C37BCDA2A37 3fd018f2=534F0124A16BE9DC "
    .. "83e6fb1e=78174323D9EBE922 e7812671=D75B81C62F6A350F 05c8a166=E6A650E439897CBC 09f8d750=13E82077FDA345F7 "
    .. "65132744=4FBFD91978E44B12 fb7f4f4b=193ADC17A8BDC898 381809f8=2C0FB1B1206440C4 893f984b=7821029302EEBFBF "
    .. "30291860=1A3F038ACF2BD608 e8162fa5=61A0F57149B92388 89d63c9b=01575FF7BC2AFD7F f522d8d0=60D831F7CE23A0A5 "
    .. "742044f6=262573A0E878A0ED ca1cb05d=24D8944D7D9CF792 4135760f=B3DE70322EB43D6F f856efdb=1D8D36576C77B53F "
    .. "b5434732=28A7ECF7735ACCEC 689e38fb=95E4B6E18DF4DC7C 38b94886=87F4CE6A6418B95E a2e8ff9e=10C16EFCC9DCA08D "
    .. "b3b4bc71=727F00B3CB5E4804 6f41c811=776BE63CD3E8B89B 89218095=E568DAE7AB872B9B 85d66b73=F75B5DE6429E66FB "
    .. "25ac4b59=5C7D88A340663474 c79273df=6ECD94725E4D3878 3e9b1465=84D519F2942CB271 e373055e=73E72509F3601BFB "
    .. "0cfea779=0AF4EFB6C20A0E02 bcacc6fb=A9EA4B826D2952D9 025f4e84=7F1C54EEC04FBE2A 190a0949=00E4D44B9673E9BB "
    .. "bb31b336=EA4675BDAC07B013 b52a3f73=5A6DC0A74C993307 308367b5=D88BE6B046B055E2 70b62180=2D8B15BA4C0B230E "
    .. "981cf7ea=85DE1B8A2D8DD8F8 ef4e56bd=E37070FBAE1E9766 5323c3a3=D10A177C2A69B23B 5d8d764d=FD4EB2BCB2A8F1BD "
    .. "91cbddaa=8285B5E0CFDCA409 332ff6e4=AEF3A5A1A27E3590 baa20821=7D4C6F847E91B3B4 b4421473=BA112E47040FDBD6 "
    .. "53700765=3E4CBF457E7A76E1 0d9c71b0=A41721D77DA63EEE 9414ceb9=51AFCB471DDF2709 b1377cd4=9A76702C6ECB1BE5 "
    .. "51957fdf=2576316EA732FE1F 82b26445=1B8D1928AD999FDA 2c4d4706=3CE02300D5C8E8D3 fa83b7da=6F1688521F0494CB "
    .. "cb65c5c9=CDA49FDFAF5A280E af9d338f=3A18CBF462E46495 667e1ad0=1DA8F9F5F51D275A 94b0054a=60A63D3F771DA9B2 "
    .. "66a60ae5=9678230FE6C3D7A9 29975587=B2169B2A71F6D359 d496e859=1DD60A0ADF98EBE1 35aa3a7c=A6A22E3347A558B6 "
    .. "3262a68d=85D9EC78F449610E fd5f2fcb=E493F173E8CF0D15 a2b0b1d7=BD826844DC65723A f578f9d4=744DA06784376C77 "
    .. "dd757aa7=DB27DB89D4A2A6C8 e7f24dfc=17F8F577DAFCD23B b96cacea=32973823B26242C6 2c9fe006=A994EC7E1DCB1CEC "
    .. "5bab7d3f=5973C6C68482D630 75c79da4=023C1A15EA019A24 eef17f72=B5D0341EE4172CF3 deb9baa9=8B60DCE962589E28 "
    .. "383e3797=7A20F213587FAD86 e41b75b3=A491A453BC5E0D15 e318f7df=3E135F3F74F00DC4 629d02cc=A347DCA7CD8948CE "
    .. "5f9464ca=E9828AF1BC8A58C1 0d49a96a=53D68B4585299CE4 30261540=853C533A000297C5 fc4e8c1a=F58A649E2E0D28E3 "
    .. "7a068821=873BB9BE58B1F5F7 ea61b00b=2E50F6B872D2A33B 92ed7092=BB19B32E7E3EE2F5 31cd4faf=28C4C20D17BACB7F "
    .. "b4b2c12f=97E7C783FE617B71 0881c14e=EEC416D748B8A810 0846f0b1=BA208EF5FC4AD903 f703a778=AEE49EF6EB7C61A7 "
    .. "77ff1497=9C8F9D56C42882B5 2fd02b02=C576E1F6D9B7656A 9a481610=C0660595A8DF5B46 1020a4cc=2E2EA7B404420292 "
    .. "eee54143=2D7D03FD721D0EC1 "

local photos = { wait = 0.12, keep = 4, loaded = {}, missing = {}, id = nil, since = 0, next = 0, tries = 0, broken = false,
    sig = "u64,u64,f32,f32,f32,f32,f32,i32,i32,i32,i32,f32,f32,f32,f32->" }

-- Asks the game for the picture. It takes a moment to load.
function photos.ask(id, p)
    p.again = clock + 0.05
    local ok, there, why = pcall(vise.gameui.texture_set, p.key)
    if ok and there ~= nil then
        p.held, p.ready = true, there == true
        return
    end
    p.fails = p.fails + 1
    p.again = clock + 1
    why = tostring(ok and why or there)
    if p.fails < 5 and (why == "out_of_memory" or why == "unavailable") then
        return
    end
    photos.loaded[id], photos.missing[id] = nil, true
    say("no picture of " .. id .. ": " .. string.sub(why, 1, 120))
end

-- The picture's key once the game can draw it.
function photos.get(id)
    local p = photos.loaded[id]
    if p == nil then
        if photos.missing[id] then
            return nil
        elseif photos.id ~= id then -- not for every car while scrolling fast
            photos.id, photos.since = id, clock
            return nil
        elseif clock - photos.since < photos.wait then
            return nil
        end
        local key = string.match(PHOTO_KEYS, " " .. id .. "=(%x+)")
        if key == nil or type(vise.gameui.texture_set) ~= "function" then
            photos.missing[id] = true
            say("no picture of " .. id .. ": " .. (key and "this VISE can't show the game's pictures" or "the game has none"))
            return nil
        end
        p = { key = "0x" .. key, ready = false, held = false, again = 0, fails = 0 }
        photos.loaded[id] = p
        photos.tries = 0
    end
    p.used = clock
    if not p.ready and clock >= p.again then
        photos.ask(id, p)
    end
    return p.ready and p.key or nil
end

-- Lets go of the one seen longest ago. The game may still hold it for a moment: then again a bit later.
function photos.tidy(keep)
    if next(photos.loaded) == nil or clock < photos.next then
        return
    end
    photos.next = clock + 0.25
    local count, oldest = 0, nil
    for id, p in pairs(photos.loaded) do
        count = count + 1
        if oldest == nil or p.used < photos.loaded[oldest].used then
            oldest = id
        end
    end
    if count <= keep or clock - photos.loaded[oldest].used < 0.5 or photos.tries >= 40 then
        return
    end
    local ok, done, why = true, true, nil
    if photos.loaded[oldest].held then
        ok, done, why = pcall(vise.gameui.texture_set_release, photos.loaded[oldest].key)
    end
    if ok and (done or why == "not_found") then -- not found: another script or the game holds it
        photos.loaded[oldest] = nil
        photos.tries = 0
        return
    end
    photos.tries = photos.tries + 1
    if photos.tries == 40 then
        say("could not let go of a picture: " .. string.sub(tostring(ok and why or done), 1, 120))
    end
end

-- In the middle of the empty part of the screen, where HoodRaticus drew it.
function photos.draw(car, about) -- about: what the row you are on does, instead of the words on the picture
    local Draw, colors, face = UI.draw, UI.look.colors, "plain"
    local left = UI.look.pause.panel_w
    local room = Draw.width() - left
    local w = math.floor(math.min(room * 0.52, 832))
    local h, strip = math.floor(w / 2), 96
    -- In the middle, but not over the game's notices: they take up the last 415 on the right
    local x, y = math.floor(math.max(left + 24, math.min(left + (room - w) / 2, Draw.width() - 440 - w))), math.floor((1080 - h - strip) / 2)
    local p = photos.get(car.id)
    if p then -- nothing behind it: the game may draw our panel and its picture in any order
        local wide = Draw.width()
        vise.native.call("GRAPHICS::_DRAW_SPRITE_WITH_UV", photos.sig, p, p, (x + w / 2) / wide, (y + h / 2) / 1080,
            w / wide, h / 1080, 0, 255, 255, 255, 255, 0, 0, 1, 1)
        Draw.rect(x, y + h, w, strip, colors.panel)
    else
        Draw.rect(x, y, w, h + strip, colors.panel)
    end
    if photos.missing[car.id] then
        Draw.text(cfg.t("No picture yet"), x + w / 2, y + h / 2 - 8, { size = Draw.cap_size(16, face), face = face,
            color = colors.footer, capline = true, align = "center" })
    end
    Draw.text(car.name .. (car.edition and " (" .. cfg.t(cfg.edition_name(car.edition)) .. ")" or ""), x + 24, y + h + 22, { size = Draw.cap_size(18, face), face = face, color = colors.text,
        capline = true, max_width = w - 220 })
    Draw.text(money(car.price), x + w - 24, y + h + 22, { size = Draw.cap_size(18, face), face = face,
        color = colors.text, capline = true, align = "right" })
    Draw.text(cfg.t(about or car.own and "Example picture: yours can look different."
        or car.used and "Example picture: color and wear can be different." or "The color can be different."),
        x + 24, y + h + 60, { size = Draw.cap_size(13, face), face = face, color = about and colors.text or colors.footer,
        capline = true, max_width = w - 48 })
end

-- Makes a page show the car of the row you are on, or its own car.
function photos.on(page, car)
    local draw = page.draw
    page.draw = function(self, on_top)
        if on_top == false then
            return
        end
        draw(self, on_top)
        local row = self.rows[self.selected]
        local now = car or row and row.car
        if now == nil or photos.broken then
            return
        end
        local ok, why = pcall(photos.draw, now, row and row.about)
        if not ok then
            photos.broken = true
            say("pictures are off: " .. string.sub(tostring(why), 1, 200))
        end
    end
    return page
end

-- One of yours for another one (HoodRaticus). old: item, name, worth, and story if it came from there. The plugin takes the old one
-- only once the new one is in the garage. line: as in car_page. rush: what of the price is for that, 0 at a dealer.
function cfg.trade(old, name, line, price, rush, bank)
    local pays = price - old.worth
    if bank and pays > bank then
        explain("With your trade-in you still pay " .. money(pays) .. ", and you have " .. money(bank) .. " in the bank.")
        return
    end
    local function sure()
        confirm("Trade in the " .. old.name .. "?", "You get " .. money(old.worth) .. " for it, "
            .. ((old.extra or 0) > 0 and money(old.extra) .. " of that for its upgrades, " or "") .. "toward the " .. name .. ". "
            .. (pays > 0 and money(pays) .. " comes out of your bank account now" .. (rush > 0 and ", " .. money(rush) .. " of it for the rush. " or ". ")
                or pays < 0 and "The other " .. money(-pays) .. " goes into your bank account. " or "You pay nothing. ")
            .. "Your old one is gone for good, with anything left inside. Park it close by, with nobody inside.", "Trade", function()
                if offer and offer.used and offer.line == line then
                    offer = nil -- there is only one of it
                end
                local kind, rest = string.match(line, "^(%a+)|(.+)$")
                send_deal(string.format("%s|%s|%d|%s|%d", kind == "used" and "lotswap" or "swap", old.item, old.worth, rest, price), name)
                deal.trade = { item = old.item, name = old.name, back = math.max(0, -pays) }
            end)
    end
    if old.story then
        cfg.ask_story({ old.item, old.name }, sure)
    else
        sure()
    end
end

-- Which of yours? Not the ones with an ad, and dealers don't take stolen ones.
function cfg.trade_page(from, list, pick)
    local rows = {}
    for _, car in ipairs(list.sell) do
        local id, name, worth = car[1], car[2], car[12] or 0
        if worth > 0 and ad_for(id) == nil then
            -- the one next to you comes first (HoodRaticus): the others have to be fetched before they can be traded in
            table.insert(rows, id == list.near and 1 or #rows + 1, UI.action(name, function()
                if car[4] then
                    explain(cfg.take_out(name))
                else
                    pick({ item = id, name = name, worth = worth, story = car[10], extra = car[13] })
                end
            end, { id = id, badge = money(worth) }))
        end
    end
    if #rows == 0 then
        explain("You have nothing to trade in. Dealers don't take stolen cars, or one you have an ad for.")
        return
    end
    local page = menu("Your trade-in", rows, { footer = "Bank: " .. money(list.bank) })
    page.parent = from
    UI.replace(from, page)
end

-- New ones are the standard edition (HoodRaticus). The game can show a special one for a moment, until the garage door is open (standard.h).
-- These two have no known standard version and stay as they come.
cfg.as_it_comes = { ["Nagasaki Street Blazer"] = true, ["Voyager"] = true }
function cfg.brand_new(name)
    return UI.info("Brand new", cfg.as_it_comes[name] and "" or "Standard edition")
end
function cfg.edition(name)
    return cfg.as_it_comes[name] and "" or " You get the standard edition."
end

-- The page of one car for sale: facts, then the two ways to have it delivered.
local function car_page(from, list, car, line, facts)
    local name, price = car.name, car.price
    local rows = facts
    local function can_pay(total)
        if total > list.bank then
            explain("You can't afford the " .. name .. ". It costs " .. money(total) .. " and you have "
                .. money(list.bank) .. " in the bank.")
            return false
        end
        return true
    end
    table.insert(rows, UI.action("Free delivery tomorrow", function()
        if not book_ok then
            explain("Orders are kept in your story save, and that is not available. Use rush delivery.")
        elseif #book.orders >= ORDER_LIMIT then
            explain("You already have " .. ORDER_LIMIT .. " cars on order.")
        elseif can_pay(price) then
            todo = function()
                UI.close_all()
                place_order(string.format("%s|%d", line, price), name, list.day)
            end
        end
    end, { id = "standard", badge = money(price) }))
    table.insert(rows, UI.action("Rush, right now", function()
        local total = price + list.rush
        if can_pay(total) then
            confirm("Buy the " .. name .. "?", money(total) .. " comes out of your bank account now, "
                .. money(list.rush) .. " of it for the rush. The car goes straight to a free space in your garage."
                .. (car.used and "" or cfg.edition(name)),
                "Buy", function()
                    send_deal(string.format("%s|%d", line, total), name)
                end)
        end
    end, { id = "rush", badge = money(price + list.rush) }))
    table.insert(rows, UI.action("Trade in your ride", function(here)
        cfg.trade_page(here, list, function(old)
            cfg.trade(old, name, line, price + list.rush, list.rush, list.bank)
        end)
    end, { id = "trade", badge = "Right now" }))
    if car.edition then
        table.insert(rows, UI.action("Special edition", function(here)
            cfg.edition_page(here, name, car.edition)
        end, { id = "edition", badge = cfg.edition_name(car.edition) }))
    end
    local page = photos.on(menu(name, rows, { footer = "Bank: " .. money(list.bank) }), car)
    page.parent = from
    UI.replace(from, page)
end

local function condition(n)
    return (n >= 88 and "Excellent" or n >= 75 and "Good" or n >= 65 and "Fair" or "Rough") .. ", " .. n .. "%"
end

local function wreck_words(n)
    return n == 1 and "1 wreck" or n .. " wrecks"
end

-- Where the ad is written: what it claims, the asking price, and how it sells.
local function ad_page(from, list, car)
    local id, name, wrecks, fair, cap, title = car[1], car[2], car[5], car[7], car[8], car[9]
    local old = ad_for(id)
    local dirty = title ~= "Clean" -- then a clean title is a lie, and only for a buyer you meet
    local lie, meet
    local claims, asks = 0, {}
    local apart = old and not meets(old) and NO_MEETING or 0
    local pace = UI.info("Buyer comes", "") -- how fast, at this price and with the setting
    local price
    local function choose(index)
        price.index = index
        pace.text = cfg.pace_word(asks[index][2])
    end
    -- Prices are in steps of $50, so on a cheap car some of them are the same.
    local function work_out(percent)
        asks, price.options = {}, {}
        local last = 0
        for _, a in ipairs(ASKS) do
            local ask = math.floor(fair[claims + apart + 1] * a[1] / 100 / 50) * 50
            if cap > 0 then
                ask = math.min(ask, cap)
            end
            if ask > last then
                last = ask
                table.insert(asks, { ask, a[2], a[3], a[1] })
                table.insert(price.options, money(ask))
            end
        end
        local index = 1
        for i, a in ipairs(asks) do
            if a[4] <= percent then
                index = i
            end
        end
        choose(index)
    end
    price = UI.choice("Asking price", {}, 1, function(_, index)
        choose(index)
    end)
    local rows = {}
    local function claim_row(label, bit, why_not, lies)
        if fair[bit + 1] <= 0 then
            table.insert(rows, UI.info(label, why_not))
            return
        end
        local on = old == nil and not lies or old ~= nil and old.claims % (bit * 2) >= bit
        claims = claims + (on and bit or 0)
        table.insert(rows, UI.toggle(label, on, function(yes)
            claims = claims + (yes and bit or -bit)
            if yes and lies and apart > 0 then
                apart, meet.value = 0, true
            end
            work_out(asks[price.index][4])
        end))
        return rows[#rows]
    end
    lie = claim_row(dirty and "Lie: clean title" or "Clean title", CLEAN_TITLE, cfg.title(id) >= 2 and "No, they found out"
        or "No, " .. string.lower(title == "Street" and "stolen" or title), dirty)
    claim_row("Never in a wreck", NEVER_WRECK, wrecks > 0 and "No, " .. wreck_words(wrecks) or "No, rebuilt")
    work_out(100)
    for i, a in ipairs(asks) do
        if old and a[1] == old.ask then
            choose(i)
        end
    end
    table.insert(rows, price)
    table.insert(rows, pace)
    meet = UI.toggle("Meet the buyer", apart == 0, function(yes)
        apart = yes and 0 or NO_MEETING
        if dirty and not yes and claims % (CLEAN_TITLE * 2) >= CLEAN_TITLE then
            claims, lie.value = claims - CLEAN_TITLE, false
        end
        work_out(asks[price.index][4])
    end)
    table.insert(rows, meet)
    table.insert(rows, UI.action(old and "Change the ad" or "List it", function()
        local chosen, current = asks[price.index], ad_for(id)
        if current == nil and #book.ads >= ADS_LIMIT then
            explain("You already have " .. ADS_LIMIT .. " cars for sale.")
            return
        end
        local street, listed = 0, nil
        for _, a in ipairs(book.ads) do
            if a.item ~= id and cfg.title(a.item) % 2 == 1 then
                street, listed = street + 1, a.name
            end
        end
        if title == "Street" and street >= cfg.stolen_sales then
            explain("You can only have one stolen car for sale at a time. Sell the " .. listed .. " first, or take its ad down.")
            return
        end
        local function place()
            local before = drop_ad(id)
            table.insert(book.ads, { item = id, name = name, ask = chosen[1], claims = claims + apart,
                left = wait_time(chosen[2]) })
            if dirty and claims % (CLEAN_TITLE * 2) >= CLEAN_TITLE then
                local ad = book.ads[#book.ads]
                for i = #cfg.notice, 1, -1 do
                    ad.lie = fair[CLEAN_TITLE + 1] <= cfg.notice[i][1] and cfg.notice[i][2] or ad.lie
                end
                ad.low = math.max(50, math.floor(fair[1] * 0.6 / 50) * 50) -- what one who notices offers: a bit under the price once caught
            end
            if write_book() then
                say(string.format("ad for the %s: %s, claims %d, buyer in %d seconds", name, money(chosen[1]), claims + apart,
                    math.ceil(book.ads[#book.ads].left)))
                tell((before and "Listing changed: " or "Vehicle listed: ") .. name .. ". Asking " .. money(chosen[1])
                    .. ". Waiting for a buyer. See My Listings.", id)
            else
                table.remove(book.ads)
                if before then
                    table.insert(book.ads, before)
                end
                tell("Your save can't be written now. The ad was not placed.")
            end
        end
        if car[10] and not old then
            cfg.ask_story(car, place)
        else
            todo = function()
                UI.close_all()
                place()
            end
        end
    end, { id = "list" }))
    local page = menu(name, rows, { footer = dirty and fair[CLEAN_TITLE + 1] > 0 and "A buyer may see through a lie" or "Meeting the buyer brings in more" })
    -- The menu shows copies of these rows, so from here on change the copies.
    for i, row in ipairs(rows) do
        if row == price then
            price = page.rows[i]
        elseif row == pace then
            pace = page.rows[i]
        elseif row == lie then
            lie = page.rows[i]
        elseif row == meet then
            meet = page.rows[i]
        end
    end
    page.parent = from
    UI.replace(from, page)
end

-- ---- stolen cars ----

local function drop_theft(t)
    local at = table.find(book.thefts, t)
    if at then
        table.remove(book.thefts, at)
        book_dirty = true
        hush(t.item, true)
    end
end

-- A place in the save for how a car looked that no other car uses.
local function free_slot()
    for slot = 1, THEFTS_LIMIT + DRESS_LIMIT + 1 do
        local taken = false
        for _, list in ipairs({ book.thefts, book.dress }) do
            for _, entry in ipairs(list) do
                taken = taken or entry.slot == slot
            end
        end
        if not taken then
            return slot
        end
    end
    return nil
end

-- What is worth keeping of a car that was just stolen. Whether it can be found is settled now, but not
-- told yet. nil if it is gone for good and there is no tracker to say so.
local function stolen_car(r, name)
    local tracked, found = book.gps[r.item] ~= nil, false
    if tracked then
        found = math.random() < GPS_FINDS[book.gps[r.item]] or cfg.gps_sure
    else
        found = math.random() < TIP
    end
    local luck = found and "luck yes" or "luck no"
    if type(r.id) ~= "string" or type(r.model) ~= "string" or r.model == NO_ITEM or #book.thefts >= THEFTS_LIMIT then
        found = false
    end
    say(string.format("the %s is stolen, tracker %s, can be found: %s (%s, model %s, others missing %d)", name,
        not tracked and "no" or book.gps[r.item] == 2 and "advanced" or "normal", found and "yes" or "no", luck, tostring(r.model), #book.thefts))
    local slot = free_slot()
    if not book_ok or slot == nil or not (found or tracked and #book.thefts < THEFTS_LIMIT) then
        return nil, tracked
    end
    local weapon = tonumber(tostring(r.weapon), 16) or 0
    weapon = cfg.weapons[weapon] and weapon or 0
    local gang = math.random()
    local t = { slot = slot, state = HIDING, left = HUNT_WAIT[1] + math.random() * (HUNT_WAIT[2] - HUNT_WAIT[1]),
        luck = (found and 1 or 0) + (tracked and 2 or 0), -- who the robber is, and what they wear: one number in the save, face + 8 * outfit
        face = (tonumber(tostring(r.face), 16) or 0) + 8 * (tonumber(tostring(r.outfit), 16) or 0),
        friend = gang < cfg.gang[1] + cfg.gang[2] and 1 or 0, guns = weapon, cash = math.floor(tonumber(r.sum) or 0), wrecks = 0, worn = 0,
        item = r.item, id = tostring(r.id), model = tostring(r.model), name = name, parts = tostring(r.parts or ""), retry = 0 }
    if t.friend == 1 then
        t.guns = weapon + 16 * cfg.weapon(math.floor(math.random() * 100))
        t.third = gang >= cfg.gang[1] and cfg.weapon(math.floor(math.random() * 100)) or nil
    end
    for _, w in ipairs(book.wrecks) do
        if w.item == r.item then
            t.wrecks = w.count
        end
    end
    for _, c in ipairs(book.cars) do
        if c.item == r.item then
            t.listing, t.worn = c.listing, c.worn
        end
    end
    t.title = cfg.title(r.item) > 0 and cfg.title(r.item) or nil
    for _, u in ipairs(book.extras) do
        if u.item == r.item and (u.had > 0 or #u.parts > u.n * 8) then
            t.had, t.had_parts = u.had, string.sub(u.parts, u.n * 8 + 1)
        end
    end
    return t, tracked
end

local function ask_hunt(t)
    t.retry = clock + HUNT_RETRY
    vise.events.emit("dealership7.ask", string.format("hunt|%s|%s|%x|%x|%x|%x|%d|%s", t.item, t.model, t.face % 8, t.face // 8,
        t.friend + (t.third and 1 or 0), t.guns + 256 * (t.third or 0), t.cash, t.parts))
end

local function give_up(t)
    if t.state == FOUND then
        vise.events.emit("dealership7.ask", "unhunt")
    end
    drop_theft(t)
end

-- It turned up. Only when nothing else is going on.
local function turns_up(t)
    if t.luck % 2 == 0 then
        drop_theft(t)
        tell("Your tracker lost the signal. The " .. t.name .. " is gone for good.")
        return
    end
    t.state, t.left, t.retry = FOUND, HUNT_TIME, 0
    book_dirty = true
    tell(t.luck >= 2 and "Your tracker found the " .. t.name .. "." or "Someone saw your " .. t.name .. ".", t.item)
end

-- Off the book first, like an order: a save in the middle never gives you the car twice.
local function fetch_back(t)
    local at = table.find(book.thefts, t)
    table.remove(book.thefts, at)
    if write_book() then
        send_deal("back|" .. t.id, t.name, nil, nil, t)
    else
        t.retry = clock + ORDER_RETRY
        table.insert(book.thefts, at, t)
    end
end

-- Only runs while a stolen car can still be found.
local function watch_thefts(dt)
    if #book.thefts == 0 or not book_ok then
        return
    end
    local hunt, counting = hunted(), false
    for _, t in ipairs(book.thefts) do
        if t.state ~= WON and not t.near and t.left > 0 then
            t.left = t.left - dt
            counting = true
        end
    end
    if counting and clock >= theft_save then
        theft_save = clock + AD_SAVE
        book_dirty = true
    end
    if waiting ~= nil or todo ~= nil or robbed ~= nil or UI.busy() then
        return
    end
    if hunt and hunt.left <= 0 then
        give_up(hunt)
        tell("Too late. Your " .. hunt.name .. " is gone for good.")
        return
    elseif hunt and not hunt.marked and meeting == nil and clock >= hunt.retry then
        ask_hunt(hunt)
        return
    end
    for _, t in ipairs(book.thefts) do
        if t.state == HIDING and t.left <= 0 and hunt == nil and meeting == nil then
            turns_up(t)
            return
        elseif t.state == WON and t.ready and clock >= t.retry then
            fetch_back(t)
            return
        end
    end
end

-- The car the player got back is in the garage, or not yet.
local function came_back(d, result, text)
    local t = d.theft
    if d.seen ~= book_seen then
        return
    elseif result.item == NO_ITEM or type(result.item) ~= "string" then
        t.retry = clock + ORDER_RETRY
        table.insert(book.thefts, t)
        book_dirty = true
        if not t.told then
            t.told = true
            tell("Can't bring the " .. t.name .. " to your garage yet: " .. text)
        end
        return
    end
    local item = result.item
    if t.listing then
        table.insert(book.cars, { item = item, listing = t.listing, worn = t.worn })
        vise.events.emit("dealership7.ask", string.format("car|%s|%s|%d", item, t.listing, t.worn))
    end
    if t.title then
        cfg.set_title(item, t.title)
    end
    if t.had then
        table.insert(book.extras, { item = item, body = 0, had = t.had, n = 0, parts = t.had_parts })
        cfg.tell_extras(book.extras[#book.extras])
    end
    if t.wrecks > 0 then
        table.insert(book.wrecks, { item = item, count = t.wrecks })
        vise.events.emit("dealership7.ask", string.format("wreck|%s|%d", item, t.wrecks))
    end
    if t.parts ~= "" then
        while #book.dress >= DRESS_LIMIT do
            table.remove(book.dress, 1)
        end
        table.insert(book.dress, { slot = t.slot, item = item, parts = t.parts, written = t.written })
        vise.events.emit("dealership7.ask", "dress|" .. item .. "|" .. t.parts)
    else
        table.insert(book.looks, { item = item })
        vise.events.emit("dealership7.ask", "look|" .. item .. "|1")
    end
    book_dirty = true
    say(text)
    if result.ok then
        hush(t.item)
        tell("Your " .. t.name .. " is back in your garage.")
        if won_car_out then
            call_wait = clock + 30
        else
            tell("Request it from Scooter Bros.")
        end
    else
        tell(text)
    end
end

-- A tracker was bought, or not.
local function fitted(d, result, text)
    if result.ok and d.seen == book_seen then
        local item, which = string.match(d.line, "^gps|(%x+|%x+)|(%d)")
        book.gps[item] = which == "0" and 1 or 2
        book_dirty = true
        tell((which == "0" and "GPS tracker fitted: " or "Advanced tracker fitted: ") .. d.name .. ".")
        -- Back to the page it was bought on (HoodRaticus), with the new balance.
        todo = function()
            cfg.back = { item = item, tab = cfg.gps_tab or 3 }
            open_store()
        end
    else
        tell(text)
    end
end

-- The page in the menu. A tip is not given away before it comes.
local function stolen_rows()
    local rows = {}
    for _, t in ipairs(book.thefts) do
        if t.state ~= HIDING or t.luck >= 2 then
            table.insert(rows, UI.action(t.name, function(from)
                local facts = {}
                if t.state == HIDING then
                    table.insert(facts, UI.info("Tracker", "Looking for it"))
                elseif t.state == WON then
                    table.insert(facts, UI.info("Coming back", "Keep a garage space free"))
                else
                    table.insert(facts, UI.info("Time left", math.ceil(t.left / 60) .. " min"))
                    table.insert(facts, UI.action("Mark it on the map", function()
                        todo = function()
                            UI.close_all()
                            t.again = true
                            ask_hunt(t)
                        end
                    end, { id = "mark" }))
                end
                if t.state ~= WON then
                    table.insert(facts, UI.action("Give up on it", function()
                        confirm("Give up on the " .. t.name .. "?", "It is gone for good then.", "Give up", function()
                            give_up(t)
                            tell("You gave up on the " .. t.name .. ".")
                        end)
                    end, { id = "give" }))
                end
                local page = menu(t.name, facts, { footer = "Stolen" })
                page.parent = from
                UI.replace(from, page)
            end, { id = "stolen" .. t.slot, badge = t.state == HIDING and "Looking" or t.state == WON and "Coming back" or "On the map" }))
        end
    end
    return rows
end

-- How getting it back goes, told by the plugin.
vise.events.on("dealership7.hunt", function(h)
    if type(h) ~= "table" then
        return
    end
    if h.state == "gone" then -- the plugin looked: the car in the street is gone
        if h.meters == 0 then
            won_car_out = nil
            if call_wait ~= nil then
                call_wait = clock
            end
        end
        return
    elseif h.state == "stays" then
        won_car_out = nil
        tell("The car in the street would not go away. It is not yours. Save and restart the game to clear it.")
        return
    end
    local t = hunted()
    if t == nil or t.item ~= h.item then
        for _, w in ipairs(book.thefts) do -- the player got out of the car they won
            if w.item == h.item and w.state == WON and h.state == "left" then
                w.ready = true
            end
        end
        if h.state == "set" then
            vise.events.emit("dealership7.ask", "unhunt")
        end
        return
    end
    if h.state == "set" or h.state == "away" then
        pins.name(h.mark, "Stolen car: " .. t.name)
    end
    if h.state == "set" then
        if not t.marked or t.again then
            hush(t.item)
            tell("Your " .. t.name .. " is on the map. Careful: whoever took it is armed.", t.item)
        end
        t.marked, t.again = true, nil
    elseif h.state == "none" then
        say("not on the map yet: " .. tostring(h.text))
        t.marked = nil
        if t.again then
            t.again = nil
            tell(tostring((string.gsub(tostring(h.text), "^FAIL ", ""))) .. ".", t.item)
        end
    elseif h.state == "near" then
        hush(t.item)
        t.near = true
        tell("That's your " .. t.name .. "!", t.item)
        if h.meters == 1 then
            tell("Somebody is with it.", t.item)
        end
    elseif h.state == "fight" then
        t.near = true
        shout("They saw you! Take them down.")
    elseif h.state == "cash" then
        t.cash = 0
        book_dirty = true
        tell("The robber has your " .. money(h.meters) .. ". Loot them to get it back.", t.item .. "+")
    elseif h.state == "clear" then
        hush(t.item)
        tell("The " .. t.name .. " is free. Take it and get away.", t.item)
    elseif h.state == "away" then
        hush(t.item)
        t.near = nil
        tell("You left. Your " .. t.name .. " is still there.", t.item)
    elseif h.state == "won" or h.state == "towed" or h.state == "nocar" then
        t.state, t.near, t.retry, t.ready = WON, nil, 0, h.state ~= "won"
        t.wrecks = t.wrecks + (h.state == "towed" and 1 or 0)
        book_dirty = true
        hush(t.item)
        if h.state == "won" then
            tell("You got your " .. t.name .. " back!", t.item)
            won_car_out = true
            tell("Park it anywhere and get out. It will disappear and go to your garage.", t.item)
        else
            tell(h.state == "towed" and "It won't drive, so we tow it to your garage." or "Your " .. t.name .. " was left behind. We bring it to your garage.", t.item .. "+")
        end
    end
end)

local function take_out(name)
    return "Drive the " .. name .. " out of the garage first, or request it from My Vehicles. Then pull over and get out."
end
cfg.take_out = take_out

-- The pages under New Cars. The plugin gives the number (prices.h).
local TYPES = { "Coupes & Sedans", "SUVs & Pickups", "Vans", "Muscle", "Classics", "Sports", "Supercars", "Off-Road", "Motorcycles" }

-- VISE drops messages with more than 512 values in them, so the plugin sends each car as one text.
local function unpack_list(list)
    local buy, used, sell = {}, {}, {}
    for id, name, price, kind in string.gmatch(list.buy, "(%x+)|([^|;]+)|(%d+)|(%d+)") do
        table.insert(buy, { id, name, tonumber(price), tonumber(kind) })
    end
    for _, text in ipairs(list.used) do
        local slot, name, price, miles, shown, rebuilt, late, as_is, edition =
            string.match(text, "^(%d+)|([^|]+)|(%d+)|(%d+)|(%d+)|(%d)|(%d)|(%d)|([%d:,]*)$")
        table.insert(used, { tonumber(slot), name, tonumber(price), tonumber(miles), tonumber(shown),
            rebuilt == "1", late == "1", as_is == "1", edition ~= "" and edition or nil })
    end
    for _, text in ipairs(list.sell) do
        local id, name, price, parked, wrecks, cut, fair, cap, title, worth, dealer, buyer, upgrades =
            string.match(text, "^(%x+|%x+)|([^|]+)|(%d+)|(%d)|(%d+)|(%d+)|([%d,]+)|(%d+)|(%a+)|(%d+)|(%d+)|(%d+)|([%d:,]*)$")
        local prices = {}
        for n in string.gmatch(fair, "%d+") do
            table.insert(prices, tonumber(n))
        end
        -- Then whether to ask first. Story: a car from the story, with a clean title. Found: registered, but the plugin
        -- did not see it happen, so it is not quite sure (the last one).
        table.insert(sell, { id, name, tonumber(price), parked == "1", tonumber(wrecks), tonumber(cut), prices,
            tonumber(cap), title == "Story" and "Clean" or title == "Found" and "Street" or title, title == "Story" or title == "Found", title == "Found", tonumber(worth),
            tonumber(dealer), tonumber(buyer), upgrades }) -- what the upgrades add, and which
    end
    table.sort(buy, function(a, b) -- cheapest first
        return a[3] < b[3] or a[3] == b[3] and a[2] < b[2]
    end)
    list.buy, list.used, list.sell = buy, used, sell
end

-- ---- settings (HoodRaticus): key bindings, how it works, general ----

function cfg.load()
    local ok, kept = pcall(function()
        return vise.storage.get("settings")
    end)
    if not ok or type(kept) ~= "table" then
        return
    end
    local open, yes, no = kept.open, kept.yes, kept.no
    if cfg.names[open] and cfg.names[yes] and cfg.names[no] and open ~= yes and open ~= no and yes ~= no then
        cfg.open, cfg.yes, cfg.no = open, yes, no
    end
    cfg.speed = cfg.paces[kept.speed] and kept.speed or cfg.speed
    cfg.rob = cfg.odds[kept.rob] and kept.rob or cfg.rob
    cfg.icons = kept.icons ~= false
    for _, l in ipairs(cfg.languages) do
        cfg.lang = kept.lang == l[1] and l[1] or cfg.lang
    end
    cfg.tested = TESTING and tonumber(kept.tested) or 0
end

function cfg.save()
    local ok, why = pcall(function()
        vise.storage.set("settings", { open = cfg.open, yes = cfg.yes, no = cfg.no, speed = cfg.speed, rob = cfg.rob, icons = cfg.icons, lang = cfg.lang, tested = TESTING and cfg.tested or nil })
    end)
    say(string.format("settings: keys %x %x %x, speed %d, robberies %d, icons %s, language %s%s", cfg.open, cfg.yes, cfg.no, cfg.speed, cfg.rob,
        tostring(cfg.icons), cfg.lang, ok and "" or ". NOT kept: " .. string.sub(tostring(why), 1, 100)))
end

cfg.uses = { { "open", "Open Curbside" }, { "yes", "Buy or accept" }, { "no", "Decline" } }

-- Waits for the new key. One that is still down from before has to be let go first.
function cfg.ask_key(which, label, page)
    cfg.wait = { which = which, label = label, page = page, up = {}, alert = cfg.alert({ title = "Press a key",
        body = "Press the new key for: " .. label .. ". It is " .. cfg.names[cfg[which]] .. " now. Use a letter, a number, an F key or "
            .. "the numpad, best one that the game and your other mods don't use.", hints = { { "B", "Cancel" } }, background = false, on_close = function()
            cfg.wait = nil
        end }) }
end

-- Only runs while a new key is asked for.
function cfg.watch()
    local w = cfg.wait
    if w == nil then
        return
    end
    for code, why in pairs(cfg.refused) do
        if vise.input.is_down(code) ~= true then
            w.up[code] = true
        elseif w.up[code] then
            w.alert:close()
            cfg.wait = nil
            cfg.typed = clock + 1
            explain(why .. ". Pick another one.")
            return
        end
    end
    for code, name in pairs(cfg.names) do
        if vise.input.is_down(code) ~= true then
            w.up[code] = true
        elseif w.up[code] then
            w.alert:close()
            cfg.wait = nil
            cfg.typed = clock + 1
            for _, use in ipairs(cfg.uses) do
                if use[1] ~= w.which and cfg[use[1]] == code then
                    explain(name .. " is already used for: " .. use[2] .. ". Pick another one.")
                    return
                end
            end
            cfg[w.which] = code
            cfg.save()
            cfg.key_page(w.page, w.page.parent, w.page.selected)
            return
        end
    end
end

-- Puts the page in the place of `from`. Back goes to `parent`.
function cfg.key_page(from, parent, at)
    local rows = {}
    for _, use in ipairs(cfg.uses) do
        table.insert(rows, UI.action(use[2], function(page)
            cfg.ask_key(use[1], use[2], page)
        end, { id = "key " .. use[1], badge = cfg.names[cfg[use[1]]] }))
    end
    table.insert(rows, UI.action("Back to standard", function(page)
        for which, code in pairs(cfg.standard) do
            cfg[which] = code
        end
        cfg.save()
        cfg.key_page(page, page.parent, page.selected)
    end, { id = "key standard" }))
    local page = menu("Key bindings", rows, { footer = "Pick one, then press the new key" })
    page.parent = parent
    page.selected = at or 1
    UI.replace(from, page)
end

function cfg.general_page()
    local languages, now = { "Automatic" }, 1
    for i, l in ipairs(cfg.languages) do
        table.insert(languages, l[2])
        now = cfg.lang == l[1] and i + 1 or now
    end
    return menu("General", {
        UI.choice("Buyers come", { "Slower", "Normal", "Faster" }, cfg.speed, function(_, index)
            for _, a in ipairs(book.ads) do -- those on their way too
                if a.left > 0 then
                    a.left = a.left * cfg.paces[index] / cfg.paces[cfg.speed]
                    book_dirty = true
                end
            end
            cfg.speed = index
            cfg.save()
        end),
        UI.choice("Robberies", { "Off", "Rare", "Normal", "Increased" }, cfg.rob, function(_, index)
            cfg.rob = index
            cfg.save()
        end),
        UI.toggle("Icons on the map", cfg.icons, function(on)
            cfg.icons = on
            cfg.save()
            if on then
                pins.due, pins.again = { clock }, 0
            else
                pins.remove()
                pins.name_row()
            end
        end),
        UI.choice("Language", languages, now, function(_, index)
            cfg.lang = index == 1 and "auto" or cfg.languages[index - 1][1]
            cfg.lang_at = 0
            cfg.save()
        end),
    }, { footer = "The same for all your saves" })
end

function cfg.help_page()
    local help = {}
    for _, topic in ipairs(HELP) do
        table.insert(help, UI.action(topic[1], function()
            cfg.alert({ title = topic[1], body = (string.gsub(topic[2], "hold Y%.", "hold " .. cfg.names[cfg.yes] .. ".")),
                hints = { { "A", "OK" } }, background = false })
        end, { id = "help " .. topic[1] }))
    end
    return menu("How it works", help, { footer = "Pick a topic" })
end

function cfg.page()
    return menu("Settings", {
        UI.action("Key bindings", function(from)
            cfg.key_page(from, from)
        end, { id = "keys" }),
        UI.submenu("How it works", cfg.help_page()),
        UI.submenu("General", cfg.general_page()),
    }, { footer = "Curbside " .. cfg.version })
end

-- The gear at the end of the Settings row: a white picture in the color of the words.
function cfg.gear(page)
    local draw = page.draw
    page.draw = function(self, on_top)
        draw(self, on_top)
        local P, Draw = UI.look.pause, UI.draw
        if on_top == false or type(P.row_mid) ~= "function" or type(Draw.picture) ~= "function" then
            return
        end
        local picture = Draw.picture("curbside_gear.png") -- loaded once, nil if it is missing
        if picture then
            local at, size = #self.rows, 30
            Draw.image(picture, P.bar_x + P.bar_w - (P.sub_text_x - P.bar_x) - size, P.row_mid(at, false) - size / 2, size, size,
                self.selected == at and UI.look.colors.ink or UI.look.colors.text)
        end
    end
    return page
end

-- Next to the buyer the app opens on the page of that car, on the row that sells it (HoodRaticus). Back goes to My Listings.
function cfg.to_the_deal(first, listings)
    for i, row in ipairs(listings.rows) do
        if row.id == "ad" .. meeting then
            listings.parent = first
            first.selected = 4
            UI.replace(first, listings)
            listings.selected = i
            row.on_select(listings, row)
            local page = cfg.deal_page
            for k, r in ipairs(page and page.rows or {}) do
                if r.id == "handcash" then
                    page.selected = k
                end
            end
            return
        end
    end
end

-- Straight to a car's own page, under Sell a Car or My Listings.
function cfg.to_the_car(first, tabs, back)
    local cars = tabs[back.tab].menu
    for i, row in ipairs(cars.rows) do
        if row.id == (back.tab == 4 and "ad" or "") .. back.item then
            cars.parent = first
            first.selected = back.tab
            UI.replace(first, cars)
            cars.selected = i
            row.on_select(cars, row)
            return
        end
    end
end

-- What you can only read comes first, what you can pick is together below it (HoodRaticus).
local function facts_first(rows)
    local facts, picks = {}, {}
    for _, row in ipairs(rows) do
        table.insert(row.on_select and picks or facts, row)
    end
    table.move(picks, 1, #picks, #facts + 1, facts)
    return facts
end

-- Under Sell a Car and in My Listings (HoodRaticus).
local function gps_row(rows, list, id, name, tab) -- tab: the page it is on, 3 Sell a Car, 4 My Listings
    local has = book.gps[id]
    if has then
        table.insert(rows, UI.info("GPS tracker", has == 2 and "Advanced" or "Fitted"))
    end
    if has == 2 or not book_ok then
        return
    end
    -- which: 0 the normal one, 1 the advanced one, 2 the advanced one instead of the normal one
    local function offer(label, which, price)
        table.insert(rows, UI.action(label, function()
            if list.bank < price then
                explain("A tracker costs " .. money(price) .. " and you have " .. money(list.bank) .. " in the bank.")
                return
            end
            confirm(label .. "?", money(price) .. " comes out of your bank account. If the " .. name
                .. " is stolen, the tracker finds it about " .. math.floor(GPS_FINDS[which == 0 and 1 or 2] * 100 + 0.5)
                .. "% of the time. It works for one theft.", "Buy", function()
                    cfg.gps_tab = tab
                    send_deal("gps|" .. id .. "|" .. which, name)
                end)
        end, { id = "gps" .. which, badge = money(price) }))
    end
    if has then
        offer("Upgrade the tracker", 2, cfg.gps_advanced - GPS_PRICE)
    else
        offer("Fit a GPS tracker", 0, GPS_PRICE)
        offer("Fit an advanced tracker", 1, cfg.gps_advanced)
    end
end

local function show_store(list)
    local new, used, sell, orders, ads, by_item, ids = {}, {}, {}, {}, {}, {}, {}
    photos.missing, photos.broken, photos.tries = { none = true }, false, 0
    for _, car in ipairs(list.buy) do
        local id, name, price, kind = car[1], car[2], car[3], car[4]
        local shown = { id = id, name = name, price = price }
        new[kind] = new[kind] or {}
        ids[name] = id
        table.insert(new[kind], UI.action(name, function(from)
            car_page(from, list, shown, "buy|" .. id, { cfg.brand_new(name) })
        end, { id = id, badge = money(price), car = shown }))
    end
    for _, car in ipairs(list.used) do
        local slot, name, price, miles, shown, rebuilt, late, as_is, edition = table.unpack(car)
        if book_ok and not book.gone[list.day .. slot] then
            local pictured = { id = ids[name] or "none", name = name, price = price, used = true, edition = edition }
            table.insert(used, UI.action(name .. (edition and " *" or ""), function(from)
                local facts = {
                    UI.info("Mileage", commas(miles)),
                    UI.info("Condition", condition(shown)),
                    UI.info("Title", rebuilt and "Rebuilt" or "Clean"),
                }
                if late then
                    table.insert(facts, UI.info("Papers", "Seller sends them later"))
                end
                if as_is then
                    table.insert(facts, UI.info("Sold as is", "No returns"))
                end
                car_page(from, list, pictured, string.format("used|%d|%d", list.day, slot), facts)
            end, { id = "used" .. slot, badge = money(price), car = pictured,
                about = edition and "* Special edition: it comes with upgrades." or nil }))
        end
    end
    for _, car in ipairs(list.sell) do
        local id, name, price, parked, wrecks, cut = table.unpack(car)
        by_item[id] = car
        local pictured = { id = ids[name] or "none", name = name, price = price, own = true }
        table.insert(sell, UI.action(name, function(from)
            local rows = { UI.info("Accidents", wrecks == 0 and (cfg.words and "None" or "Clean") or wreck_words(wrecks)) }
            local title, honest = car[9], 0
            for i, fair in ipairs(car[7]) do
                if title == "Clean" or i % 2 == 1 then -- what it brings without a lie
                    honest = math.max(honest, fair)
                end
            end
            if car[10] and not car[11] then
                table.insert(rows, 1, UI.info("Story car", "From the main story"))
            elseif title ~= "Clean" then
                table.insert(rows, 1, UI.info("Title", title == "Street" and "Stolen, falsely registered" or title))
            end
            if cut > 0 then
                table.insert(rows, UI.info("Price cut", cut .. "% off"))
            end
            if (car[14] or 0) > 0 then
                table.insert(rows, UI.action("Upgrades", function(here)
                    cfg.upgrades_page(here, name, car)
                end, { id = "upgrades", badge = "Up to " .. money(car[14]) }))
            end
            if ad_for(id) then
                table.insert(rows, UI.info("Advertised", "See My Listings"))
            else
                table.insert(rows, UI.action("Sell it yourself", function(here)
                    if not book_ok then
                        explain("Ads are kept in your story save, and that is not available.")
                    elseif car[7][1] <= 0 then
                        explain("Request the " .. name .. " from My Vehicles first, so you know what shape it is really in.")
                    else
                        ad_page(here, list, car)
                    end
                end, { id = "advertise", badge = car[7][1] > 0 and "About " .. money(honest) or "Not seen yet" }))
            end
            local quick, pays, about = cfg.quick_buyer(title)
            table.insert(rows, UI.action(quick, function()
                if parked then
                    explain(take_out(name))
                    return
                end
                local function sure()
                    confirm("Sell the " .. name .. "?", pays .. money(price) .. " into your bank account. "
                        .. "It is gone for good, with anything left inside. Stand next to it, with nobody inside.", "Sell", function()
                            send_deal(string.format("sell|%s|%d", id, price), name)
                        end)
                end
                if car[10] then
                    cfg.ask_story(car, sure)
                else
                    sure()
                end
            end, { id = "sell", badge = parked and "Garaged" or money(price), about = about }))
            gps_row(rows, list, id, name, 3)
            local page = photos.on(menu(name, facts_first(rows), { footer = "Bank: " .. money(list.bank) }), pictured)
            page.parent = from
            UI.replace(from, page)
        end, { id = id, badge = money(price), car = pictured }))
    end
    for _, o in ipairs(book.orders) do
        table.insert(orders, UI.action(o.name, function()
            confirm("Cancel this order?", "The " .. o.name .. " has not been paid for, so it costs nothing.",
                "Cancel order", function()
                    local at = table.find(book.orders, o)
                    if at then
                        table.remove(book.orders, at)
                        local listing = listing_of(o.line)
                        if listing then
                            book.gone[listing] = nil
                        end
                        write_book()
                        hush(o.line)
                        tell("Order cancelled: " .. o.name)
                    end
                end)
        end, { badge = o.day >= list.day and "Tomorrow" or "Due" }))
    end
    for _, a in ipairs(book.ads) do
        local car = by_item[a.item]
        local status = a.left > 0 and "Waiting" or "Buyer found"
        local pictured = { id = ids[a.name] or "none", name = a.name, price = a.ask, own = true }
        table.insert(ads, UI.action(a.name, function(from)
            local rows = { UI.info("Asking price", money(a.was or a.ask)) }
            if a.was then
                table.insert(rows, UI.info("Offer now", money(a.ask)))
            end
            if a.left <= 0 and meets(a) and a.kind then
                local who = profile(a)
                table.insert(rows, UI.action("Buyer", function(here)
                    local facts = {
                        UI.info("Name", who.name), UI.info("Reviews", who.reviews), UI.info("Account", who.account),
                        UI.info("Pays with", a.cash == 1 and "Cash only" or "Cash or BuckMe"), UI.info("Says", who.words),
                        UI.action("Turn them down", function()
                            todo = function()
                                UI.close_all()
                                next_buyer(a)
                                tell("You turned them down. Waiting for another buyer.", a.item)
                            end
                        end, { id = "no" }),
                    }
                    if meeting ~= a.item then -- first, so it is not missed
                        table.insert(facts, #facts, UI.action("Meet the buyer", function()
                            todo = function()
                                UI.close_all()
                                ask_meeting(a)
                            end
                        end, { id = "yes" }))
                    end
                    local about_page = menu("Your buyer", facts, { footer = "Asking " .. money(a.was or a.ask) })
                    about_page.parent = here
                    UI.replace(here, about_page)
                end, { id = "who", badge = who.name }))
            else
                table.insert(rows, UI.info("Status", a.left > 0 and "Waiting for a buyer" or "Buyer found"))
            end
            local function hand_row(label, pay, where)
                table.insert(rows, UI.action(label, function()
                    if car and car[4] then
                        explain(take_out(a.name))
                        return
                    end
                    if pay and talk_down(a) then -- they had not looked at the car yet
                        todo = UI.close_all
                        return
                    end
                    confirm("Hand over the " .. a.name .. "?", "You get " .. money(a.ask) .. " " .. where .. ". "
                        .. "It is gone for good, with anything left inside. "
                        .. (pay and "Stand next to it at the meeting, with nobody inside." or "Stand next to it, with nobody inside."),
                        "Hand over", function()
                            hand_over(a, pay)
                        end)
                end, { id = "hand" .. (pay or ""), badge = car and car[4] and "In a garage" or money(a.ask) }))
            end
            local function meet_row(label)
                table.insert(rows, UI.action(label, function()
                    todo = function()
                        UI.close_all()
                        ask_meeting(a)
                    end
                end, { id = "meet" }))
            end
            if a.left <= 0 and not meets(a) then
                hand_row("Hand it over", nil, "in your bank account")
            elseif a.left <= 0 then
                if meeting ~= a.item then
                    table.insert(rows, UI.info("Pays with", a.cash == 1 and "Cash only" or "Cash or BuckMe"))
                    meet_row("Meet the buyer")
                else
                    table.insert(rows, 1, UI.info("Right car?", right_car())) -- 8 rows is the most that fits
                    hand_row("Hand over for cash", "cash", "in cash")
                    if a.cash ~= 1 then
                        hand_row("Hand over for BuckMe", "bank", "in your bank account")
                    end
                    if a.full and a.talk == 1 then
                        table.insert(rows, UI.action("Hold out", function()
                            confirm("Hold out for " .. money(a.full) .. "?", "They may pay it, meet you halfway or walk off.",
                                "Hold out", function()
                                    hold_out(a)
                                end)
                        end, { id = "hold", badge = money(a.full) }))
                    elseif a.full == nil then
                        meet_row("Pick another spot")
                    end
                end
            elseif car and car[7][1] > 0 then
                table.insert(rows, UI.action("Change the ad", function(here)
                    ad_page(here, list, car)
                end, { id = "change" }))
            end
            if meeting ~= a.item and car then -- at the meeting all 8 rows can be in use
                gps_row(rows, list, a.item, a.name, 4)
            end
            table.insert(rows, UI.action(a.full and "Send them away" or a.was and "Keep the car" or "Take it down", function()
                todo = function()
                    UI.close_all()
                    if a.full then
                        next_buyer(a)
                        tell("You sent them away. Waiting for another buyer.", a.item)
                        return
                    end
                    drop_ad(a.item)
                    tell("Ad taken down: " .. a.name)
                end
            end, { id = "down" }))
            local page = photos.on(menu(a.name, facts_first(rows), { footer = "Bank: " .. money(list.bank) }), pictured)
            page.parent = from
            UI.replace(from, page)
            cfg.deal_page = page
        end, { id = "ad" .. a.item, badge = status, car = pictured }))
    end
    for i, row in ipairs(ads) do -- the one you are in or next to comes first, as under Sell a Car (HoodRaticus)
        if (list.driven or list.beside) and list.sell[1] and row.id == "ad" .. list.sell[1][1] then
            table.insert(ads, 1, table.remove(ads, i))
            break
        end
    end
    local stolen = stolen_rows()
    local kinds = {}
    for kind, title in ipairs(TYPES) do
        if new[kind] then
            table.insert(kinds, UI.submenu(title, photos.on(menu(title, new[kind], { footer = "Bank: " .. money(list.bank) }))))
        end
    end
    say(string.format("open, %d new, %d used, %d to sell, %d on order, %d for sale", #list.buy, #used, #sell, #orders, #ads))
    local function page(title, rows, empty)
        if #rows == 0 then
            table.insert(rows, UI.info(empty))
        end
        return UI.submenu(title, photos.on(menu(title, rows, { footer = "Bank: " .. money(list.bank) })))
    end
    local main = {
        page("New Cars", kinds, "Nothing in stock"),
        page("Used Cars", used, book_ok and "Come back tomorrow" or "Not available on this save"),
        page("Sell a Car", sell, "No cars to sell yet"),
        page("My Listings", ads, "Nothing for sale"),
        page("On Order", orders, "Nothing on order"),
    }
    if #stolen > 0 then
        table.insert(main, page("Stolen From You", stolen))
    end
    table.insert(main, UI.submenu("Settings", cfg.page()))
    local first = cfg.gear(menu("Curbside", main, { footer = "Bank: " .. money(list.bank) }))
    first:open()
    claim(true)
    local back = cfg.back
    cfg.back = nil
    if back then
        cfg.to_the_car(first, main, back)
    elseif list.here and meeting ~= nil then
        cfg.to_the_deal(first, main[4].menu)
    end
end

-- Yesterday's sold listings are no use any more.
local function tidy_book(day)
    for listing in pairs(book.gone) do
        local on = tonumber(string.sub(listing, -7, -2)) -- the day has six digits, see listing_of
        if on ~= day then
            book.gone[listing] = nil
            book_dirty = true
        end
    end
end

vise.events.on("dealership7.list", function(list)
    if waiting ~= "list" or type(list) ~= "table" then
        return
    end
    waiting = nil
    if list.why then
        cfg.back = nil
        tell((string.gsub(tostring(list.why), "^FAIL ", "")))
    else
        tidy_book(list.day)
        unpack_list(list)
        -- The menu opens on our own tick, not inside this event.
        todo = function()
            show_store(list)
        end
    end
end)

local function mark_order(d, text)
    if d.seen ~= book_seen then
        return
    end
    d.order.retry = clock + ORDER_RETRY
    table.insert(book.orders, d.order)
    book_dirty = true
    if not d.order.told then
        d.order.told = true
        tell("Can't deliver the " .. d.name .. " yet: " .. text)
    end
end

-- Sold or stolen: nothing about it is worth keeping here. See stolen_car.
local function forget_car(item)
    if book.gps[item] then
        book.gps[item] = nil
        book_dirty = true
    end
    for i, d in ipairs(book.dress) do
        if d.item == item then
            table.remove(book.dress, i)
            book_dirty = true
            break
        end
    end
    for i, c in ipairs(book.cars) do
        if c.item == item then
            table.remove(book.cars, i)
            book_dirty = true
            break
        end
    end
    for i, t in ipairs(book.titles) do
        if t.item == item then
            table.remove(book.titles, i)
            book_dirty = true
            break
        end
    end
    drop_ad(item)
    cfg.drop_extras(item)
    if drop_look(item) then
        vise.events.emit("dealership7.ask", "look|" .. item .. "|0")
    end
    for i, w in ipairs(book.wrecks) do
        if w.item == item then
            table.remove(book.wrecks, i)
            book_dirty = true
            break
        end
    end
end

-- ---- robberies ----

-- You kept the car. Its ad goes back up, for somebody else.
local function robbery_over()
    local a = robbed.ad
    robbed = nil
    if ad_for(a.item) == nil then
        table.insert(book.ads, a)
        next_buyer(a)
    end
end

-- Your answer to the robber. Not answering is declining.
local function answer_robber(pays)
    robbed.until_ = nil
    local knife = cfg.weapons[robbed.ad.weapon or 0].knife
    local shot = math.random() < (pays and SHOT_PAID or knife and cfg.knife_declined or SHOT_DECLINED)
    say(pays and "you pay the robber" or "you decline")
    vise.events.emit("dealership7.ask", (pays and "pay|" or "refuse|") .. (shot and "1" or "0"))
end

-- True once the key has been held long enough. One that was already down when the gun came out
-- has to be let go first.
local function focused()
    return robbed.focus == 2 or robbed.focus == 1 and vise.input.is_down(KEY_FOCUS) == true
end

-- key: "yes" or "no"
local function held(key, dt)
    local down = vise.input.is_down(cfg[key]) == true
    local focus = focused()
    local so_far = robbed.held[key]
    if not down then
        robbed.held[key] = 0
    elseif not focus then
        robbed.held[key] = math.min(so_far, 0)
    elseif so_far >= 0 then
        robbed.held[key] = so_far + dt
    end
    return robbed.held[key] >= HOLD_TIME
end

-- The choices, while you focus on the robber: words, the key in a white square, and a bar that
-- fills as you hold it. On the right at mid height: the game's own focus choices are lower down.
local function choosing()
    return robbed ~= nil and robbed.until_ ~= nil and not UI.busy() and focused()
end

local function draw_choice(words, letter, time, y)
    local H, Draw = UI.look.hints, UI.draw
    letter, words = string.upper(letter), cfg.t(words)
    local dark, high = { 2, 2, 4, 1 }, 38
    local size, right = Draw.cap_size(22, "heavy"), Draw.width() - 60
    local box = #letter == 1 and high or math.ceil(Draw.measure(letter, Draw.cap_size(20, "heavy"), "heavy")) + 20
    local x = right - box
    Draw.round_rect(x - 2, y - 2, box + 4, high + 4, 8, dark)
    Draw.round_rect(x, y, box, high, 6, { 249, 249, 249, 1 })
    Draw.text(letter, x + box / 2, y + 9, { size = Draw.cap_size(20, "heavy"), face = "heavy", color = dark,
        align = "center", capline = true })
    for _, d in ipairs({ { -2, -2 }, { 2, -2 }, { -2, 2 }, { 2, 2 }, { 0, 0 } }) do
        Draw.text(words, x - 16 + d[1], y + 8 + d[2], { size = size, face = "heavy", capline = true, align = "right",
            tracking = H.tracking, color = d[1] == 0 and UI.look.colors.text or dark })
    end
    local part = math.min(1, math.max(0, time) / HOLD_TIME)
    if part > 0 then
        local wide = Draw.measure(words, size, "heavy", H.tracking) + 16 + box
        Draw.rect(right - wide, y + high + 6, wide, 4, UI.look.colors.thumb)
        Draw.rect(right - wide, y + high + 6, wide * part, 4, UI.look.colors.pink)
    end
end

-- Buying the car you stand at. Not during a robbery or a deal, or while the store is open.
local function buying()
    return offer ~= nil and robbed == nil and deal == nil and waiting == nil and todo == nil and not UI.busy()
end

local function watch_offer(dt)
    if offer == nil then
        return
    elseif not buying() then
        offer.held = -1 -- let go first
        return
    end
    for _, control in ipairs(BUY_CONTROLS) do
        pcall(UI.draw.native_call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, control, false)
    end
    if vise.input.is_down(cfg.yes) ~= true then
        offer.held = 0
    elseif offer.held >= 0 then
        offer.held = offer.held + dt
    end
    if offer.held < HOLD_TIME then
        return
    end
    local car = offer
    car.held = -1
    local u = car.used
    local function buy()
        confirm("Buy the " .. (u and "used " or "") .. car.name .. "?", (u and commas(u.miles) .. " miles. Condition: " .. condition(u.shown)
            .. ". Title: " .. (u.rebuilt and "Rebuilt" or "Clean") .. ". Sold as is: it can be worse than it looks. " or "")
            .. money(car.price) .. " comes out of your bank account now. "
            .. "Yours goes straight to a free space in your garage. The color can be different." .. (u and "" or cfg.edition(car.name)), "Buy", function()
                if u and offer == car then
                    offer = nil -- there is only one of it
                end
                send_deal(string.format("%s|%d", car.line or "buy|" .. car.id, car.price), car.name)
            end)
    end
    local old = car.old
    if old == nil then
        buy()
        return
    end
    local rows, pays = {}, car.price - old.worth
    if u then
        rows = { UI.info("Mileage", commas(u.miles)), UI.info("Condition", condition(u.shown)), UI.info("Title", u.rebuilt and "Rebuilt" or "Clean") }
    else
        rows = { cfg.brand_new(car.name) }
    end
    table.insert(rows, UI.info("Your ride", old.name))
    table.insert(rows, UI.action("Trade it in", function()
        cfg.trade(old, car.name, car.line or "buy|" .. car.id, car.price, 0)
    end, { id = "trade", badge = pays < 0 and "You get " .. money(-pays) or "You pay " .. money(pays) }))
    table.insert(rows, UI.action("Buy and keep yours", buy, { id = "buy", badge = money(car.price) }))
    menu(car.name, rows, { footer = car.dealer }):open()
end

UI.hud(function()
    if buying() then
        draw_choice("HOLD TO BUY " .. (offer.used and "USED " or "") .. string.upper(offer.name) .. " (" .. money(offer.price) .. ")", cfg.names[cfg.yes], offer.held, 560)
    end
    if not choosing() then
        return
    end
    if robbed.can then
        draw_choice("HOLD TO ACCEPT (" .. money(robbed.sum) .. ")", cfg.names[cfg.yes], robbed.held.yes, 560)
    end
    draw_choice("HOLD TO DECLINE", cfg.names[cfg.no], robbed.held.no, 625)
end)

local function watch_robbery(dt)
    if robbed == nil or robbed.until_ == nil then
        return
    end
    for _, control in ipairs(ROBBED_CONTROLS) do
        pcall(UI.draw.native_call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, control, false)
    end
    local pays, declines = held("yes", dt), held("no", dt)
    if pays and robbed.can then
        answer_robber(true)
    elseif declines or clock >= robbed.until_ then
        answer_robber(false)
    end
end

-- How a robbery goes, told by the plugin.
vise.events.on("dealership7.rob", function(r)
    if type(r) ~= "table" then
        return
    end
    if r.state == "gun" then
        if deal == nil or deal.ad == nil or deal.ad.item ~= r.item or deal.seen ~= book_seen then
            return
        end
        robbed = { ad = deal.ad, seen = book_seen, item = r.item, sum = r.sum, can = r.can == true, until_ = clock + ANSWER_LIMIT,
            focus = 0, held = { yes = -1, no = -1 } }
        waiting, deal, meeting = nil, nil, nil
        shout("\"Give me " .. money(r.sum) .. "!\"" .. (robbed.can and "" or " You can't pay that."))
        tell("Focus on them (right mouse), " .. (robbed.can and "hold " .. cfg.names[cfg.yes] .. " or " .. cfg.names[cfg.no] or "then hold " .. cfg.names[cfg.no]) .. ".")
        return
    end
    if r.state == "looted" then
        tell("You take back " .. money(r.sum) .. ".")
        return
    elseif r.state == "lost" then
        tell("The " .. money(r.sum) .. " you paid is gone.") -- they left with it, or you left without looting them
        return
    end
    if robbed == nil or robbed.item ~= r.item then
        return
    end
    local has = tonumber(r.sum) or 0 -- your cash, still on the robber
    local name = robbed.ad.name
    if r.state == "focus" then
        robbed.focus = r.sum
        return
    end
    if r.state == "paid" then
        shout("You hand over " .. money(r.sum) .. ".")
        return
    end
    robbed.until_ = nil
    if r.state == "shoot" then
        shout(r.text == "knife" and "They come at you with a knife!" or "They shoot at you!")
    elseif r.state == "leaves" then
        shout("\"Idiot.\" They take your ride!")
        tell("Stop them and you keep it.")
    elseif r.state == "ran" then
        shout("You ran. They take your ride!")
    elseif r.state == "away" then
        -- Only if this is still the same save. Loading another one clears "robbed" here.
        check_book()
        if robbed ~= nil and robbed.seen == book_seen and book_ok then
            vise.events.emit("dealership7.ask", "take|" .. r.item)
        end
    elseif r.state == "gone" then
        robbed = nil
        local theft, tracked = stolen_car(r, name)
        forget_car(r.item)
        shout("Your " .. name .. " was stolen.")
        if tracked then
            tell("Your tracker is looking for it.")
        end
        if theft then
            table.insert(book.thefts, theft)
            book_dirty = true
        end
    elseif r.state == "flees" then
        robbery_over()
        shout("They see your gun and run.")
        tell("You keep your ride. Your ad is still up.")
    elseif r.state == "down" then
        robbery_over()
        shout("The robber is down. You keep your ride.")
        if has > 0 then
            tell("Loot them to get your " .. money(has) .. " back.")
        end
        tell("Your ad is still up.")
    elseif r.state == "kept" then
        robbery_over()
        shout("The robber runs. You keep your ride.")
        if has > 0 then
            tell("They still have your " .. money(has) .. ".")
        end
        tell("Your ad is still up.")
    elseif r.state == "failed" then
        robbed = nil
        tell((string.gsub(tostring(r.text), "^FAIL ", "")))
    end
end)

vise.events.on("dealership7.result", function(result)
    if type(result) ~= "table" or deal == nil then
        return
    end
    waiting = nil
    local d = deal
    deal = nil
    local text = string.gsub(tostring(result.text), "^FAIL ", "")
    if d.theft then
        came_back(d, result, text)
        return
    elseif string.match(d.line, "^gps|") then
        fitted(d, result, text)
        return
    end
    local listing, selling = listing_of(d.line), string.match(d.line, "^sell|(%x+|%x+)|")
        or string.match(d.line, "^quick|(%x+|%x+)|") or string.match(d.line, "^rob|(%x+|%x+)|") or string.match(d.line, "^hand|(%x+|%x+)|")
    if d.seen == book_seen then
        if not selling and result.paid and result.item ~= NO_ITEM then
            table.insert(book.looks, { item = result.item })
            book_dirty = true
            vise.events.emit("dealership7.ask", "look|" .. result.item .. "|1")
        end
        if listing and result.paid and result.item ~= NO_ITEM then
            table.insert(book.cars, { item = result.item, listing = listing, worn = 0 })
            book_dirty = true
            vise.events.emit("dealership7.ask", string.format("car|%s|%s|0", result.item, listing))
        elseif listing and not result.paid and d.order == nil then
            book.gone[listing] = nil
            book_dirty = true
        end
        if d.trade and result.traded then
            forget_car(d.trade.item)
        elseif selling and result.ok then
            if d.ad and meeting == selling then
                call_wait = clock + CALL_LIMIT
                meeting = nil -- the plugin ended it with the sale
            end
            forget_car(selling)
        end
    end
    if d.order and not result.paid then
        mark_order(d, text)
    elseif d.ad and not result.ok then
        mark_ad(d, text)
    elseif result.ok then
        say(text)
        if d.trade and result.traded then
            tell("Traded in: " .. d.trade.name)
        elseif d.trade then
            tell("You kept your old one.")
            tell("So you paid the full price.")
        end
        tell((selling and "Sold: " or d.order and "Delivered: " or "Bought: ") .. d.name .. (d.ad and " for " .. money(d.ad.ask) .. (result.cash and " in cash" or "") or ""))
        if call_wait ~= nil and selling then
            tell("Wait for my OK to use Scooter Bros.")
        end
        if type(result.cash) == "number" then
            tell("You now carry " .. money(result.cash) .. ".")
        end
        if not selling then
            tell("It's in your garage. See My Vehicles.")
            if d.trade and result.traded and d.trade.back > 0 then
                tell(money(d.trade.back) .. " went into your bank account.")
            end
            if listing and d.order == nil then
                tell("This one won't be restocked until tomorrow.")
            end
        end
    else
        tell(text)
    end
end)

-- The new one is there, but the old one can't be taken yet: somebody sits in it, or it was moved.
vise.events.on("dealership7.trade", function(t)
    if type(t) == "table" and deal ~= nil and deal.trade then
        tell(string.find(tostring(t.text), "sitting", 1, true) and "Get out of your old one to finish the trade." or tostring(t.text) .. ".")
    end
end)

-- While a buyer drives your old car away, the game still counts it as out. A car you call then comes
-- without its mark on the map, or not at all. The plugin says when the game is done with it.
local function may_call()
    won_car_out = nil
    if call_wait ~= nil then
        call_wait = nil
        tell("OK, you can request a car from Scooter Bros.")
    end
end
vise.events.on("dealership7.free", may_call)

-- A bought car was out for the first time and is the standard version now. "now" stands for its parts: the
-- plugin looks again next time, because the game does not always keep them. Without it: done.
vise.events.on("dealership7.standard", function(car)
    if type(car) ~= "table" then
        return
    elseif type(car.now) ~= "string" then
        drop_look(car.item)
        return
    end
    for _, l in ipairs(book.looks) do
        if l.item == car.item and l.now ~= car.now then
            l.now = car.now
            book_dirty = true
        end
    end
end)

-- A car you got back has its old look for good now.
vise.events.on("dealership7.dressed", function(car)
    for i, d in ipairs(book.dress) do
        if type(car) == "table" and d.item == car.item then
            table.remove(book.dress, i)
            book_dirty = true
            return
        end
    end
end)

-- A used car has shown up for the first time. Now the truth comes out.
vise.events.on("dealership7.arrived", function(car)
    if type(car) ~= "table" then
        return
    end
    for _, c in ipairs(book.cars) do
        if c.item == car.item then
            c.worn = car.hidden and 2 or 1 -- 2: worse than the seller said
            book_dirty = true
        end
    end
    if car.as_is then
        tell(string.format("Your %s: engine %d%%, body %d%%.", tostring(car.name), car.engine, car.body))
        if car.engine < 100 or car.body < 100 then
            tell("Pay 'n' Spray can repair it.")
        end
    end
    if car.hidden then
        tell("That's worse than the seller said.")
    end
    if car.stolen then
        tell("Your " .. tostring(car.name) .. " turns out to be stolen.")
    end
    if car.hidden or car.stolen then
        tell("An honest ad brings in less now.")
    end
end)

-- The player crashed a car bought in a store. It stays on the record, repaired or not.
vise.events.on("dealership7.wreck", function(car)
    if type(car) ~= "table" or type(car.count) ~= "number" then
        return
    end
    local entry
    for _, w in ipairs(book.wrecks) do
        if w.item == car.item then
            entry = w
        end
    end
    if entry == nil then
        entry = { item = car.item }
        table.insert(book.wrecks, entry)
    end
    entry.count = car.count
    book_dirty = true
    hush("wreck" .. car.item)
    tell(tostring(car.name) .. ": " .. wreck_words(car.count) .. " on record", "wreck" .. car.item)
    -- On the way to a buyer: they still want the car, but not for that price. The new one is
    -- worked out from the fair price the plugin sends, without the claim that is a lie now.
    local a = ad_for(car.item)
    if a and meeting == car.item then
        local claims = a.claims % NEVER_WRECK
        local fair = type(car.fair) == "table" and tonumber(car.fair[claims + 1]) or 0
        local offer = math.floor(math.min(fair, a.ask) * ANGRY / 50) * 50
        if offer > 0 then
            a.was, a.full = a.was or a.ask, nil
            a.ask, a.claims = offer, claims
            a.low = a.low and round50(a.low * ANGRY)
            say(string.format("crashed on the way: the offer for the %s is now %s", a.name, money(offer)))
            hush(a.item)
            tell("Your buyer won't like that.", a.item)
            return
        end
    end
    -- The ad's price, and maybe what it says, are no longer right.
    if drop_ad(car.item) then
        tell("Your ad for it is down. List it again.")
    end
end)

-- The player drives a stolen car that could be sold. Good for a few seconds: they may get out again.
cfg.street_until = 0
vise.events.on("dealership7.street", function()
    if book_ok and not book.hinted then
        cfg.street_until = clock + 10
    end
end)

-- A car off the street was registered at Pay 'n' Spray. The plugin saw it happen.
vise.events.on("dealership7.registered", function(car)
    if type(car) ~= "table" or type(car.item) ~= "string" or not book_ok then
        return
    end
    cfg.set_title(car.item, 1)
    if car.name == "" and car.never then
        tell("Curbside doesn't deal in vehicles like this.")
        return
    elseif car.name == "" then
        tell("Curbside can't sell this vehicle yet. That may change in a future update.")
        return
    end
    tell(car.name .. " registered.")
    tell("It's under Sell a Car in Curbside. It still counts as stolen.")
end)

-- Puts the tile on the phone. A phone that is put away answers "not yet", so this repeats.
local function make_tile(p)
    local g = vise.gameui
    if not g.available() then
        return
    end
    if icon_key == nil then
        local ok, key, why = pcall(g.picture_load, ICON, APP .. "_icon")
        if not ok or (type(key) ~= "string" and type(key) ~= "number") then
            say("no phone icon: " .. tostring(ok and why or key))
            return
        end
        icon_key = key
        -- The phone's icon is round. Notices show a square, so they get the one that fills its corners.
        local fine, square = pcall(g.picture_load, "curbside_notice.png", APP .. "_notice")
        notice_key = fine and type(square) == type(key) and square or nil
        local good, tall = pcall(g.picture_load, "curbside_tall.png", APP .. "_tall")
        tall_key = good and type(tall) == type(key) and tall or nil
    end
    local ok, id, why = pcall(p.app_add, APP, "CURBSIDE", icon_key)
    if ok and type(id) == "number" then
        tile = id
        say("the phone tile is ready")
    elseif why == "not_supported" then
        tile_off = true
        say("this VISE has no phone tiles. Use Numpad +")
    else
        say("no phone tile yet: " .. tostring(ok and why or id))
    end
end

local function watch_tile()
    local p = phone()
    if tile_off or p == nil then
        return
    end
    if tile == nil then
        if clock >= tile_try then
            tile_try = clock + TILE_RETRY
            make_tile(p)
        end
        return
    end
    if clock < tile_check then
        return
    end
    tile_check = clock + POLL
    local ok, opened, why = pcall(p.app_poll, tile)
    if ok and opened == tile then
        open_store()
    elseif ok and why == "not_found" then
        tile = nil -- a save was loaded, so the tile is made again
        claimed = false
        last_said = nil
    end
end

-- The first time with this save: where to find us. Once, and not in the middle of something.
local function watch_help()
    if book.helped or not book_ok or clock < help_at or tile == nil or #notices > 0 or waiting ~= nil or meeting ~= nil
        or robbed ~= nil or UI.busy() then
        return
    end
    book.helped = true
    book_dirty = true
    tell("New on your phone: Curbside. Buy and sell cars there. How it works: see Settings in the app.")
end

-- The first time in a stolen car with this save (HoodRaticus): that it can be sold. Once, and only while nothing else goes on.
function cfg.watch_street()
    if clock >= cfg.street_until or not book.helped or #notices > 0 or waiting ~= nil or meeting ~= nil or robbed ~= nil
        or UI.busy() then
        return
    end
    cfg.street_until = 0
    book.hinted = true
    book_dirty = true
    tell("Want to sell this stolen ride?")
    tell("Register it at Pay 'n' Spray first.")
    tell("Then sell it in Curbside.")
end

-- Is the game's phone in the player's hand? In a car only the first question works.
local function phone_out()
    local call = vise.native.call
    local ok, ped = pcall(call, "PLAYER::PLAYER_PED_ID", "->h")
    if not ok or ped == nil then
        return false
    end
    local ran, busy = pcall(call, "PED::IS_PED_RUNNING_MOBILE_PHONE_TASK", "h,b->b", ped, false)
    if ran and busy == true then
        return true
    end
    local read, state = pcall(call, "MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED", "h->i32", ped)
    return read and type(state) == "number" and state ~= -1
end

-- Enter and Backspace on the game's phone. Not in our store or another mod's phone app,
-- which use those keys themselves. The game is only asked when one of them is pressed.
local function watch_keys()
    for key, line in pairs(PHONE_KEYS) do
        if vise.input.just_pressed(key) and not UI.busy() and todo == nil and clock >= release_until then
            local p = phone()
            local ok, s
            if p and type(p.screen_state) == "function" then
                ok, s = pcall(p.screen_state)
            end
            if not (ok and type(s) == "table" and s.native_overlay_busy) and phone_out() then
                vise.events.emit("dealership7.ask", line)
            end
        end
    end
end

vise.on_tick(function(dt)
    clock = clock + (dt or 0)
    cfg.clock = clock
    if not vise.native.available() then
        return
    end
    watch_keys()
    cfg.watch()
    watch_tile()
    send_notices()
    if clock >= book_check then
        check_book()
    end
    if book_dirty and book_ok then
        write_book()
    end
    if not book.helped then
        watch_help()
    end
    if not book.hinted and cfg.street_until > 0 then
        cfg.watch_street()
    end
    watch_orders()
    cfg.watch_restock()
    watch_ads(dt or 0)
    watch_thefts(dt or 0)
    watch_robbery(dt or 0)
    watch_offer(dt or 0)
    pins.watch()
    if call_wait ~= nil and clock >= call_wait then
        may_call()
    end
    if vise.input.just_pressed(cfg.open) then
        open_store()
    end
    if waiting ~= nil and clock >= waiting_until then
        local late = waiting
        waiting = nil
        deal = nil
        tell(late ~= "deal" and "The Curbside plugin is not answering. Check that curbside.asi is installed."
            or "No answer about your last deal. Check your bank and garage before you save.")
    end
    if todo ~= nil then
        local run = todo
        todo = nil
        run()
    end
    photos.tidy(UI.busy() and photos.keep or 0)
    -- The menu code only runs while the store is open, and just after it closes.
    if UI.busy() then
        release_until = clock + RELEASE_TIME
    end
    if clock >= release_until and (choosing() or buying()) then
        UI.tick(dt) -- draws the choices
    end
    if clock < release_until then
        for _, control in ipairs(PHONE_CONTROLS) do
            pcall(UI.draw.native_call, "PAD::DISABLE_CONTROL_ACTION", "i32,u32,b->", 0, control, false)
        end
        UI.tick(dt)
        if not UI.busy() then
            claim(false)
        end
    end
end)

if type(vise.on_unload) == "function" then
    vise.on_unload(function(reason)
        local p = phone()
        if reason ~= "shutdown" then
            pins.remove()
        end
        if reason ~= "shutdown" and p and tile then
            claim(false)
            pcall(p.app_remove, tile)
        end
    end)
end

cfg.load()
vise.log("[curbside] STORE script loaded")
