# AntiFake Extended System Advanced 2.8.0

Who is who on a **Soldat Dedicated Server 2.8.2 (Soldat 1.7.1)**: accounts, names, computers,
addresses, where people play from, what Steam says about them, and which accounts belong to the
same person.

Author: **Dominik (TryHackX)** - MIT License. Runs next to [ZitroStats](../ZitroStats-Core/README.md)
and does not get in its way.

---

## Contents

1. [How it works](#how-it-works)
2. [Installation](#installation)
3. [Commands](#commands)
4. [What a player may ask](#what-a-player-may-ask)
5. [Visits and where people play from](#visits-and-where-people-play-from)
6. [Steam](#steam)
7. [Accounts that look like one person](#accounts-that-look-like-one-person)
8. [The database](#the-database)
9. [MySQL](#mysql)
10. [A website](#a-website)
11. [Colours](#colours)
12. [Every setting](#every-setting)
13. [Building from source](#building-from-source)
14. [Troubleshooting](#troubleshooting)
15. [Changes in 2.8.0](#changes-in-280)
16. [Changes in 2.7.1](#changes-in-271)
17. [Changes in 2.7.0](#changes-in-270)
18. [Changes in 2.6.0](#changes-in-260)
19. [Changes in 2.5.0](#changes-in-250)
20. [Changes in 2.4.0](#changes-in-240)
21. [Changes in 2.3.0](#changes-in-230)
22. [Changes in 2.2.1](#changes-in-221)
23. [Changes in 2.2.0](#changes-in-220)
24. [Changes in 2.1.1](#changes-in-211)
25. [Changes in 2.1](#changes-in-21)

---

## How it works

```
Soldat server
  |
  |  events: join, leave, tick, chat, admin command
  v
antifake.pas (ScriptCore 3)
  |  reads the players, passes commands on, prints lines
  v
antifake_dll.dll / .so (native, threads of its own)
     accounts, indexes, searching, visits, geo, Steam, multi-accounts,
     storage, journal, MySQL, and every table that is drawn
```

While the server runs, the game thread is never held for longer than it takes to copy a few
strings, and **nothing in the script ever waits**. A command goes through this path:

1. The player types it. The script remembers it and returns at once.
2. On the next tick the script hands it to the library. The library checks - in string compares
   and numbers - whether it is one of ours, whether that player may ask it and whether it is too
   soon after the last one, then starts a worker and returns.
3. The worker parses the arguments, looks accounts up, reads the directory, builds the table -
   whatever the command needs - and puts the finished lines in a buffer.
4. Every tick the script asks whether there are lines, and sends `LinesPerTick` (4) of them to
   the player. When there are none left and the worker is done, it stops asking; a worker that
   takes longer than `TaskTimeoutSeconds` (30) is given up.

No step blocks: there is no `Sleep`, no `WaitFor` and no busy loop anywhere in the script, and
everything that takes time (searching, locating an address, asking Steam, writing the file,
writing to MySQL) has a thread of its own and answers later. Only when the script stops (a
`/recompile` or the end of the server) does the library wait for its own threads - a search, a
lookup, a question to Steam, the last exchange with MySQL or a full write that is running -
each for a limited time.

---

## Installation

AntiFake works alone: it needs neither ZitroStats nor a website. Extract the release into a
folder of its own - not into the server - and with the server stopped run there (Python 3.9 or
newer):

```
python3 install.py /srv/soldat/ctf
```

`/srv/soldat/ctf` is the folder with `server.ini`. The same command installs AntiFake and, when it
is there already, upgrades it: it replaces the script and the library together, removes the
compiled script of the old version (`antifake.psb`), and leaves `settings.ini` and the database as
they are. What it replaced goes to `antifake-program/` in the server folder; copied back over the
new files it is the way back.

`--settings privacy-strict` starts a new installation with one of the files of `Example-configs/`,
`--settings /root/antifake.ini` with a file of yours, the `settings.ini` of another server for
example. `--set Section.Key=Value` gives one value and can be repeated. The installer asks nothing,
so a script can run it:

```
python3 install.py /srv/soldat/ctf --settings /root/antifake.ini --set MySQL.MysqlServerId=2
```

Keep passwords in the file: the list of processes shows what stands in the command.

**By hand:** copy the `AntiFake-Extended` folder into `scripts/` (**the folder name must not contain
a space**: ScriptCore refuses to load a library from a path with one). For an upgrade replace
`antifake.pas` and the library of the same release together and delete `antifake.psb`: the server
may run that one instead of compiling the new `antifake.pas`.

Then, for a new installation:

1. Set `Scripting=1` under `[NETWORK]` and `AllowDlls=1` under `[ScriptCore3]` in `server.ini`.
2. On Linux the library of the release needs a 32-bit glibc 2.34 or newer; on an older system build
   it there: `sh source_dll/build.sh` (see [Building from source](#building-from-source)). It puts
   the new library in under another name and renames it over the old one: a running server keeps the
   library it loaded and takes the new one at its next start or `/recompile`.
3. Start the server. `nickreg/antifake.dat` appears by itself, and the folders `nickreg`,
   `nickreg/backup` and `logs/antifake` are made when they are missing. A database of an older
   version in the server folder (`antifake.dat`) moves into `nickreg` at the first start - see
   [The database](#the-database).

The settings are in `settings.ini` next to the script. Every value has a built-in default, so a
missing file or a missing line changes nothing. `Example-configs/` holds complete `settings.ini`
files for typical servers - a public server, a private or clan server where players may see more,
a privacy-strict server (players see only themselves, no geo lookups) and several servers on one
MySQL database - with a `README.txt` saying what each one changes; copy the one that fits over
`settings.ini` (keep a backup) and fill in what it asks for. The file is read when the script starts (with
the server, or at a `/recompile`). A `;` after a space starts a comment, also behind a value; a
password that contains ` ;` itself goes in double quotes (`MysqlPassword` and `SteamApiKey`
lose them; any other value keeps quotes as they are). `SteamApiKey` belongs only in the
server's own `settings.ini`; never publish it, or the file with it still in there.

At start, the console gets a line like `version <x>, settings read (N out of range, N
unknown)`: how many settings.ini lines were outside their range and kept their default, and
how many were not recognised, with the first three names (`not a key: ...`). Two kinds of mistakes
do more than that, so a slip of the pen never deletes anything:

- **A retention key** (`AddressDays`, `MaxAddresses`, `NameDays`, `HwidDays`, `VisitKeepDays`,
  `VisitKeepCount`, `GeoKeepDays`) with an empty or wrong value, or with its name mistyped by a
  letter or two (`AdressDays`), adds `no valid value for <key>: trimming paused` to that line:
  nothing is cut until it is fixed and the settings are read again. With `Engine = mysql` the other
  servers take that limit as "for ever" meanwhile and do not cut by it either. A key that is not
  there at all keeps its default.
- **A file that says nothing sure about the database**: settings.ini cannot be read, `Engine` is
  none of the three words, or `Engine = mysql` or `mirror` stands with a `MysqlServerId` that is no
  number. The run then works on the database file alone and nothing is cut, not even by
  `ProfileDays`. What the players do in such a run goes into the file and nobody puts it into the
  shared database later: the next start with a right settings.ini reads the database instead. So
  fix the line and start the server again soon.

---

## Commands

`/antifake` prints all of them, and shows a player only what that server lets them use;
`/af_help <command>` (`!af_help` for a player) explains one, also in the forms below
(`/af_help visitsp`), within the same reach. The
commands ZitroStats has as well carry the prefix `af_`: `af_search`, `af_status`, `af_help` and
the pages of a list, `af_next`, `af_prev` and `af_page n`; the same names without the underscore
work too (`/afsearch`, `!afnext`), and so does `/af` with a space: `/af help`, `/af search Kowal`,
`/af visits 7d`. `/af` alone is the help.

Admins type `/`; everybody else types `!` in the chat. An answer that names another command - the
next page of a list, a usage line - names it the way that works for the one who asked.

**Rights by SteamID.** People who are no admins of the server can have commands of the admins:
`[Rights]` in `settings.ini` names them by their SteamID, as moderators or as admins, with the
commands each of the two may use. They type them with `/`, as an admin does, and get the same
answers, with addresses and computers in full; `/antifake` shows what they have. The rights come once
Steam has confirmed the player, never by a name or a computer, and the log says `(by SteamID)` beside
the command. With ZitroStats 7.32.0 or later on the same server nothing has to be written there: the
people of its website's panel (**Community → Moderators and admins**) and of its own `settings.ini`
count here too. `/storage` and `/af_forget` have to be named in a list, `*` does not mean them.

**Naming an account.** `<name>` is a nick or a part of it, `#id` an account number. One letter
is enough, and the closest name wins: the whole name, then a name that begins with the text, then
one with a word that begins with it, then any other; between two of the same kind a player on
the server first, then the shorter name (`u` finds `up` before `hardkorowy koksu`), then the one
that played last. `/af_search` lists its results the same way, without looking at who is on
the server. Only the name an account has now counts; when nobody has it, the answer points to
`/searchall`, which looks through the older ones.

**Names, `#numbers` and quotes.** `#12` means account 12. When a player is also named exactly
`#12`, the account still answers, with a note of how to write the name in quotes to reach the
player instead; when there is no account 12, the player of that name is taken, with the same
kind of note. A name in double quotes is always a name - never an account number, a row, a slot
or a word a command reads on its own - for every command that takes a player (`af_status`,
`statusa`, `visits`, `uniquevisits`, `locations`, `lastvisits`, `lastvisitors`, `privacy`,
`privacyall`, `checkp`, `showlocate`, `steam`, `multi`, `locate`) and for the value in `checkd`,
`af_search`, `searchall`, `smartsearch`, `visitsof` and `storage restore`. Several words make one
name with no quotes needed (`/visits zz two` asks about "zz two"), except where a trailing word
would otherwise be read as something else: a sort word right after a name in `/privacy` and
`/privacyall` (`/privacy n Big Time` reads "Time" as the sort and asks only about "Big" - write
`/privacy n "Big Time"`), and the whole argument of `/multi` (`stats`, `top` and `strong` are
read as a name unless they stand alone). `/visitsof` reads a country of several words the same
way and looks its code up among the places already seen (`/visitsof United Kingdom` is
`/visitsof GB` once the server has seen a visit from there); a name it does not know is answered
with "no place located so far has that name". The help repeats the rule: `a name in double
quotes is always a name: "#1" is the player named #1, #1 the account`.

Left without a name, a command that names an account (`af_status`, `steam` and the like) answers
about your own account; the console has none of its own and has to name a player.

Every command that names an account also comes in three more forms, as in ZitroStats:

| Form | The account |
| :-- | :-- |
| `<command>id <slot>` | of the player in that server slot (`/online` shows the slots) |
| `<command>p <row>` | in that row of the last list you got - the first column of a list numbers its rows |
| `<command>i <position>` | of the player at that position of the ZitroStats ranking (`!top`), found here by the SteamID, an account without Steam by its computer (ZitroStats 5.7 or newer), or else by the whole name - then a warning says it may be somebody else's account; needs ZitroStats on the same server |

For example `/visitsid 3`, `/visitsp 2` after an `/af_search`, `/visitsi 1`, `/uniquevisitsi 5`,
`/locationsp 4`, `/statusap 2`, `/privacyid n 5`, `/multip 1`. The words after the name stay
the same (`/visitsi 1 30d masked`). An empty slot, a row the list does not have, a position
nobody holds or a server without ZitroStats is said so.

### Your own account (2.3.0)

| Command | What it does |
| :-- | :-- |
| `!af_days [7d\|30d]` | on how many of the last 7 or 30 days, today included, you began a visit, and how many visits are kept; no dates. `PlayerVisits` decides it |
| `!af_balance` | your time recorded: the share playing and the share spectating. `PlayerStatus` decides it |
| `!af_help <command>` | one command explained: its form, what it answers and its ranges; a command of the admins or out of your reach is not told |

### Who is who

| Command | What it does |
| :-- | :-- |
| `/af_search <name>` | accounts whose current name contains this |
| `/searchall <name>` | the same, through every name ever used; `Name found` is the one that matched, the closest of them |
| `/smartsearch [lev\|jaro\|token] [min %] [all] <name>` | names that are nearly this one |
| `/statusa <name\|#id>` | one account: when, how long, from where, what it is tied to |
| `/privacy <n\|s\|h\|i> <name\|#id>` | what the account uses now |
| `/privacyall <n\|s\|h\|i> <name\|#id>` | the whole history |
| `/checkp <n\|s\|h\|i> <name\|#id>` | this account against all the others |
| `/checkd <n\|s\|h\|i> <value>` | which accounts have this name, computer or address; a player finds the address of somebody else by its first two numbers only. With `#id` in place of a Steam account, a computer or an address it compares that account, as `/checkp` |
| `/listprofiles [sort] [asc\|desc]` | every account, in the order below |
| `/online`, `/showid` | the players on the server and their accounts |
| `/steam [name\|#id]` | what Steam says |

`sort` is one of `id`/`number`/`num`/`nr`, `name`/`nick`/`nickname`, `time`/`played`/`playtime`/
`playedtime`, `logins`/`login`/`joins`/`join`/`count`, `last`/`seen`/`lastseen`/`latest`,
`first`/`registered`/`new`/`firstseen`, `names`, `ips`/`ip`/`addresses`/`address`,
`computers`/`computer`/`hwids`/`hwid`/`pcs`/`pc`, or `steam`/`steams`/`steamids`. Said alone, a
sort word puts the most, the newest or the end of the alphabet first; nothing said sorts by
account number, lowest first. `asc`/`ascending` or `desc`/`descending`, in either order, or the
old `+`/`-` behind the word (`count+`), says which way instead. The list opens with a line
saying how it is sorted (`All accounts, by logins, highest first...`), and sorting by logins,
last seen or first seen adds that as a last column - every other sort keeps the account's time
played there. A word that is not one of these, or two sort words at once, is answered with what
is wrong (`Not a sort: <word>.` or `One sort at a time, not <words>.`), the usage line and the
full list of words.

### Visits and places

| Command | What it does |
| :-- | :-- |
| `/visits [name] [range] [masked\|clean]` | when, how long and from where |
| `/uniquevisits [name] [range] [masked\|clean]` | one row per address, with the last visit from it |
| `/locations [name] [range]` | one row per country, with the last visit from there |
| `/visitsp`, `/visitsid`, `/visitsi` and the same for `uniquevisits` and `locations` | the same about the account in a row of your last list, in a slot, or at a position of the ZitroStats ranking (see above) |
| `/visitstats [range]` | the countries of the whole server, with shares |
| `/visitstats coverage [7d\|30d]` | what the visits kept miss: no country, no server mark (they may overlap) |
| `/visitsof <country> [range]` | who comes from there |
| `/lastvisits [range]` | the newest visits of everybody: when, how long, the account, the name used, the address and the place; at most `LastVisitsRows` (500) |
| `/lastvisitors [range]` | who came to the server, one row per account, the last visit first: how often, how long in all, the address of the last visit and its place |
| `/locate [name]`, `/locateall` | where the players on the server are: an admin sees the address, the country and its code, the region, the city, the postcode, whether it is a proxy, a server room or a mobile line, the provider and the host name |
| `/showlocate <n\|s\|h\|i> <name\|#id>` | the places of an account and of every account with the same name, Steam id, computer or address |
| `/geosearch <place> [key:value]` | accounts that played from there: two letters are the code of a country or a continent (`pl`, `eu`), a longer word a part of the name of a country, a region or a city. The provider, the host name, the postcode and the time zone need their key: `isp:`, `dns:`, `zip:`, `timezone:` (`dns:` and `zip:` for admins only); `proxy:1`, `hosting:1`, `mobile:1` narrow it down |

A `range` is `7d` (or any other number of days), `all`, `today`, `yesterday`, one day
(`2026-09-01`) or two days in order (`2026-09-01..2026-09-20`), the last one whole; without one a
list covers all the visits kept. A time said wrong is refused with these forms, and the line above
a list says the time it covers. `masked` leaves only the visits through a VPN or a server room,
`clean` only the others. `sort:` with `id`, `count`, `time`, `latest` or `first` puts the rows in
another order than the newest first, and `id-`, `count+`, `time+`, `latest+` and `first-` turn it
round; `sort:first` shows the first visit of each row instead of the last. A player named like one
of these words is asked for in double quotes (`/visits "today"`).

`/lastvisitors` typed with `/` is the table above: one row per account, its last visit first,
with the address and the place. Typed with `!` - by a player, or by an admin who prefers the
players' form - it is the simple table instead: who came, when, how often and for how long, and
on which account, with no address and no place; `masked` and `clean` are ignored there for a
player too - whether a visit came through a VPN is a kind of place, the same as the address.

### Accounts that look like one person

| Command | What it does |
| :-- | :-- |
| `/multi [sort]` | every account tied to another one, closest first; `id`, `count`, `time`, `latest` or `first` puts them in another order |
| `/multi <name\|#id>` | one account and everything it is tied to |
| `/multi strong` | only what is worth telling an admin about: the pairs a notice at a join would name, with those an admin has judged after them |
| `/multi top` | the computers the most accounts have played from |
| `/multi topaddresses` | the same for addresses |
| `/multi stats` | how many pairs an admin has judged |
| `/multiset <id> <id> same\|family\|ignore\|clear` | write down what a pair is |
| `/af_pair <a> <b>` | why two accounts of this server look tied: the points of each signal and of the names, the thresholds of a report and the verdict; a hint, no decision. A number alone is the number of an account here; a nick of digits goes in double quotes |
| `/steamstatus` | how the asking of Steam is going |
| `/steamstatus freshness` | how old the Steam data is: fresh, to be asked again, of another Steam account, missing (sums only) |

### The database

| Command | What it does |
| :-- | :-- |
| `/storage` | the file, the journal, MySQL and the state. What needs an admin - a database that could not be read, a setting that stops the cutting, a shared database that went back - is also told once to every admin in the game, whenever they come |
| `/storage save` | write the whole database now; you hear when it is written |
| `/storage backups` | the copies that are kept |
| `/storage restore <name>` | put one back (the old file is kept, never deleted); it is read at the next start |
| `/storage mirror` | `Engine = mirror`: write the copy into MySQL now; you hear when it is done |
| `/storage retention` | every limit of keeping: the value of this server and the one in effect, and whether the cutting works |
| `/storage preview visits` | what the limits of the visits in effect would take now (by age, then by count); nothing is changed |
| `/af_forget <#id> [code]` | remove an account for good, from the copies too: first it shows the account and a code, then the same line with that code does it ([Forgetting an account](#forgetting-an-account)) |

---

## What a player may ask

`[PlayerCommands]` has one line per group, and each takes one word:

- `off` - admins only,
- `self` - a player may ask about themselves and nobody else,
- `all` - a player may ask about anybody.

```ini
PlayerVisits = self          ; !visits, !uniquevisits, !locations; !lastvisits (all)
PlayerVisitStats = all       ; !visitstats - countries and counts, no addresses, no names
PlayerVisitsOf = off         ; !visitsof <country>
PlayerStatus = self          ; !mystatus and !af_status (self) and !statusa <player> (all)
PlayerNames = self           ; !mynames (self), !privacy and !privacyall (all)
PlayerSteam = self           ; !steam
PlayerLocate = self          ; !locate (self), !locate <player> / !locateall (all)
PlayerProfiles = off         ; !online, !listprofiles, !showid
PlayerSearch = off           ; !af_search, !searchall, !smartsearch, !checkd, !checkp, !geosearch,
                              ; !showlocate
PlayerMulti = off            ; !multi
PlayerHelp = all             ; !antifake and the pages of a list
PlayerLastVisitors = all     ; !lastvisitors - who came, when and for how long, no addresses
```

With `self`, a player who names somebody else, or uses a slot, a row of a list or a ranking
position, is told that on this server they may ask only about themselves; a range or a filter
of the visits is still fine (`!visits 7d`). With `all` the player asks about anybody the way an
admin does. `PublicCommands = 0` turns every `!` command off at once, whatever these say. Admins
always have everything through `/`.

`!lastvisitors` has its own reach, `PlayerLastVisitors`: the list itself is about other players,
so `off` and `self` both mean admins only, and only `all` opens it to players - who then see it
without addresses or places, the same table an admin gets by typing `!lastvisitors` instead of
`/lastvisitors`. Naming a player inside `!lastvisitors` still takes the reach of `PlayerVisits`.

`!mystatus` and `!statusa` show the accounts tied to the one asked about - the closest of them
and the list of accounts that share something with it - only to whom `PlayerMulti` lets ask
`/multi` about that account: an admin, everybody with `all`, the player about their own account
with `self`. An admin's list has the accounts with the same names too; a player's comes from the
Steam accounts, computers and addresses only, so it costs the server one account, not all of
them, and leaves out what `/multi` leaves out (an address more accounts share than
`MultiAccountMaxShared`, every address with `MultiAccountByAddress = 0`). With
`PlayerMulti = off` (the default) a player's status says nothing about other accounts.

**Addresses stay with the admins.** Whatever a player may ask, an address is shown whole only to
an admin and to the player it belongs to; everybody else sees its first two numbers
(`83.22.*.*`), and `!checkd` finds it by no more than these. A Steam account or a computer is
shown whole the same way; everybody else sees its first 3 characters and `***`. `!locate` shows a
player the country, the city and the provider; an admin sees the address and everything known
about the place.

Flood protection is the same idea as the heavy lists of ZitroStats: one command per player per
`CommandCooldownSeconds` (3), one list per `HeavyCooldownSeconds` (10), and at most
`MaxListsPerSecond` (3) lists a second on the whole server. `!mystatus` and `!statusa` count as
lists. Admins are not held back.

---

## Visits and where people play from

**Which account a player is.** At every join, and at every change of nick, the account is
found by the Steam account, or else by a computer it played from. Of several accounts of that
computer it is one without a Steam account of its own, the one the computer was used on last. An
account with its own Steam account belongs to somebody: a player with another Steam account never
gets it, and a player without Steam only when the computer has no other account. The name and the
address never decide. Nothing known: a new account.

Steam answers a moment after the join, and the join waits for that answer for 8 seconds at
most: until then the player is in `/online` without an account, and `!mystatus` and the other
commands about oneself say what they wait for. When Steam refuses or stays silent, the computer
decides; a player without Steam therefore gets the account 8 seconds after the join, and the
play time counts from the join. When Steam answers later than that and the answer points to
another account, the player is moved there and what the join wrote into the first one is taken
out again (a "correction" in the console). Each account keeps its names, Steam accounts,
computers and addresses, each with its logins, play time and first and last use, and its visits.

**The demo recorder.** A server with `AutoRecord = 1` in `server.ini` records its demos through a
player of its own, "DEMO", that Soldat counts as human: it has no computer, the address 0.0.0.0
and the Steam id of the server, which changes with every start. Since 2.2.0 it never gets an
account (before, it got a new one at every start). The cleanup empties the accounts it got - and
those a server of 2.1.1 on the same database still makes - but only an account where all of this
holds: every address is 0.0.0.0 and every visit came from there without a computer, it has no
computer, no time played (the recorder only watches), no decision of an admin, and no Steam id
another account has too. The name is not looked at. With `Engine = mysql` the emptied account
goes into the database like any change - as the empty account of the library, the row `afforget`
leaves too: 341 zero bytes, no name, no Steam account, no last game - and from there to every
server, also while the cutting is held; the report of the cleanup counts them (`N account(s) of
the demo recorder emptied`). The rule trusts that no real client comes with the address 0.0.0.0
and no computer: one that did would pass unchecked, like the recorder. A server has one recorder,
so when a second slot matches the rule at the same time the console and the log say so
(`warning: 2 players have the address 0.0.0.0 and no computer, like the demo recorder ...`);
look at that slot.

Every join is written into the account: when it started, how long it lasted, the name, the
computer, the address, the country, and how sure that location is. Joining and leaving in a
loop does not make new rows: a visit from the same address is extended for
`VisitCooldownMinutes` (10); with 0 it is extended all day, so an account has one visit a day for
each address. An account keeps `VisitKeepCount` (50) visits, not older than
`VisitKeepDays` (365); `VisitKeepCount = 0` means the most an account can keep, 200. With
`Engine = mysql` these are the limits in effect of every server ([A website](#a-website)).
A visit keeps its own name, address and computer: `AddressDays`, `NameDays` and `HwidDays` cut
the lists of the account, not its visits, and the place of an address stays for `GeoKeepDays`.
For a shorter time shorten all of them.

**How sure the location is**, 0-100, starts at 100 and loses:

| Sign | Cost |
| :-- | :-- |
| proxy or VPN | -60 |
| server room (hosting) | -50 |
| mobile network | -15 |
| no host name known for the address | -5 |
| nothing known about the address | 0, and the visit is marked `no-geo` |

The addresses are located through [ip-api.com](https://ip-api.com) (over plain HTTP), once per
address, on a thread of its own. `Enabled = 0` under `[Geo]` stops anything from leaving the
server. No more than 40 lookups start in any one minute, whatever asks for them (`MaxLookups`
only limits how many run at once; `1` makes them strictly one at a time); a lookup that gets no
answer pauses the next ones for a minute, then two, four and so on, up to 30 minutes, and when
ip-api.com says its own limit is reached, they wait as long as it asks. An address that could
not be located is asked about again after `RetrySeconds` (600), a location older than
`RefreshDays` (90) is looked up again when somebody plays from it, and one that has not been
looked up for `GeoKeepDays` (365) is forgotten by the daily cleanup. The addresses of everybody on
the server are looked at once a minute, so a visit gets its place also when the service did not
answer at the join. Local and private addresses (and IPv6 ones) are never looked up.

Once a join's address is located, the server tells everybody "`<name>` joined from `<place>`"
(`ColorGood`); at most one such line is sent a tick, so a wave of joins is announced one at a
time over the next ticks instead of all at once. Nothing is said for a local address, for one
that is not located within `LocateTimeoutSeconds` (30), or for the players who were on the
server already when the database had been read.

Admins read a little more in the same line: `Nick joined from Poland (ISO: PL) (VPN)`. The marks are
`VPN` (a VPN or a proxy), `server room` (an address of a hosting company) and, with a
[Steam key](#steam), `banned on Steam 12 days ago` for a VAC or a game ban of the last year. Nobody
else sees them. They inform and accuse nobody: the services that tell a VPN are wrong now and then.

---

## Steam

The game server knows only the number. The name on Steam, the country, the age of the account
and the bans are public and come from the Steam Web API.

```ini
[Steam]
SteamApiKey =                 ; empty = nothing is asked of Steam at all
SteamRefreshDays = 7          ; an account already known is asked about again after this long
SteamBatchSize = 25           ; how many in one request (Steam allows 100)
SteamCurlPath = curl          ; the request goes through curl, which Windows 10 and Linux have
SteamTimeoutSeconds = 10       ; how long one request may take, 2-30 seconds
```

A free key for your own server: https://steamcommunity.com/dev/apikey

Soldat shows an account as `S1885850061` (the 32-bit number); the Steam Web API wants the
64-bit form. The library converts both ways. Without a key `/steam` answers that the Steam part
is off. The key is letters and digits only; anything else counts as a value out of range and
leaves Steam off. Questions go out in batches of `SteamBatchSize`, at most one batch a second,
and the key goes to curl on its input, never on its command line, so it never shows up in a
process list or a crash report.

`/steamstatus` says what went wrong when something does - no curl, no answer in time, Steam
refusing the key (HTTP 401 or 403), or an answer that is not data. Steam refusing the key
stops the questions with one line in the console; nothing more is asked until `SteamApiKey`
changes. Any other failure pauses the next batch for a minute, then two, four and so on, up to
an hour; the accounts of the one that failed wait for another turn, at most three times until
Steam answers about them, and then for the next join of their players. At most 500 accounts wait
for their turn; one already asked about within `SteamRefreshDays` is not asked again.

---

## Accounts that look like one person

Two accounts are tied together when they were played from the same computer, the same Steam
account, the same address or the same /24 network. Each of those is a signal, and the score is
the signals added up:

| Signal | Points |
| :-- | :-- |
| the same computer | 60 |
| the same Steam account | 60 |
| the same address | 25 |
| the same network (only when the address differs) | 10 |
| almost the same name | 30 |
| a similar name | 15 |
| a name a little like it | 6 |

The admins hear about a pair when it reaches `MultiAccountReportScore` (55) points on at least
`MultiAccountMinSignals` (1) signals: said once when such a player joins, in the console and to
every admin in the game (built on a worker, so the join itself costs nothing), and in the log.
With those numbers **every shared computer is reported**, and a shared address on its own (25)
is not - a whole block behind one address is not worth a word. A pair has at most 4 signals
(computer, Steam, address or network, name); `MultiAccountMinSignals` 5 or 6 counts as 4.
`MultiAccountByAddress = 0` leaves addresses and networks out, so only a shared computer or
Steam account ties two accounts. Two names made of signs alone (`***`) are the same name only
when they are the same signs.

The second line of the notice has the commands for that account:
`/multi #162 to look at it; /multiset #162 <id> same|family|ignore ends it for that pair.`

`/statusa` and `!mystatus` name the closest of the tied accounts, first of all one nobody has
judged. The title is "Looks like one person with" only for a pair the notice would name, and
"Tied to other accounts" for any other; a pair an admin has judged has the decision behind it.

`/multi` always shows everything, whatever the threshold is: one row per account tied to at
least `MultiAccountMinLinks` (1) others - how many it is tied to, the score and the closest of
them, and what an admin has said about that pair - with a second line underneath naming what
ties it to all of them and why the closest one looks like the same person.

An address (or a /24 network) that more than `MultiAccountMaxShared` (20) accounts have played
from is a public one - a school, a cafe, a block - and is skipped. **A computer is not treated
that way**: twenty accounts on one machine is not a cafe, it is twenty accounts on one machine,
and `/multi top` is there to find exactly that; only more than `MultiAccountMaxSharedComputer`
(200) accounts on one computer or one Steam account are skipped, to bound the work. At most
`MultiAccountMaxLinks` (25) tied accounts are collected per account.

An admin writes down what a pair really is with `/multiset <id> <id> same|family|ignore|clear`.
A pair that has been judged is never reported again. A decision needs two accounts that hold
somebody; when it cannot be written down, the answer says why.

---

## The database

`nickreg/antifake.dat` (`DatabaseFile`) holds the accounts, the geo cache, the visits, the
Steam data and the admin decisions, next to the data of ZitroStats. On top of it:

- **While it loads.** Every command except `/antifake` (or `!antifake`) answers "The database
  is still being read; try again in a moment." until the database has been read.
- **A `/recompile` while people are playing** tells the admins in the game, the console and the
  log once the database has been read again: `AntiFake Extended <x>: script compiled, database N
  accounts loaded in X ms` (or `..., but the database could not be read`). The notices about the
  players who are there already are not said again, and their logins are not counted again.
- **A journal.** Every `JournalSeconds` (10) whatever changed - logins, play time, visits, what
  Steam said - is appended to `nickreg/antifake.jrn`, so a server that is killed loses seconds instead
  of the quarter of an hour between two full writes. The journal carries the size and the time
  (UTC) of the file it belongs to, so a journal from another copy of the database is ignored
  (`/storage` says so), and a change to or from summer time never throws a good one away. A
  journal past 64 MB takes nothing more until the next full write. A new database (no file yet) is
  written as soon as the script starts, so the journal works from the first minute. Every
  record carries a checksum: a damaged record ends the replay there, and `/storage` says so.
  A journal that could not be written or started again (a full disk, a file held by another
  program) makes the stop of the script write the whole database instead.
- **A full write** every `SaveIntervalMinutes` (15) while something changed (players join, play
  or leave), and on `/storage save` (or `/storage now`): to a temporary file, then swapped in;
  the old file is kept as `.bak`. After that the journal starts again empty, with whatever
  changed while the write ran. Nothing is written before the database has been read
  completely, so a server stopped during the reading never writes an empty database over the
  file.
- **When the script stops** (a `/recompile` or the end of the server) only the journal is
  written, and the next start puts it on top of the file, so nobody waits for a full write.
  That start writes the file at once, on a thread of its own, and the journal is started again
  only after that write: until then it is the only copy of those changes on disk.
  Without the journal (`JournalSeconds = 0`), with a journal that is full, or while a full write
  runs, the whole database is written then. After `JournalSeconds` was set to 0 the next start
  still reads the journal the last stop wrote.
- **The daily cleanup** (`[Retention]`) runs a minute after the start and then once a day
  (with `Engine = mysql`: after the first exchange of the run, with the limits in effect of
  every server - [A website](#a-website)), and empties the accounts of the demo recorder.
  It and the full write run on threads of their own and take the accounts one at a time: a
  player who joins meanwhile waits for one account, not for all of them. `ProfileDays` empties
  an account nobody has played on for that long: its number is kept, but its names, computers,
  addresses, visits, Steam data and admin decisions go, the number is reused by the next new
  player, and the cleanup report counts them. Skipped with `Engine = mysql`, where the other
  servers may still be using the account.
- **Copies with rotation.** One copy of the finished file every `BackupHours` (24) into
  `nickreg/backup` (as `antifake-<date>.dat`, beside the copies of ZitroStats), keeping the
  newest `BackupKeep` (7). A copy gets its name once it is whole. A database kept in the server
  folder itself keeps its copies in `antifake-backups`.
- **A file that cannot be read is never overwritten.** The server says so and writes nothing
  until an admin looks at it. `/storage restore <name>` puts a copy back and keeps the file that
  was there as `.replaced-<date>`, and its journal as `.replaced-<date>.jrn` - **nothing is
  ever deleted**. The copy is read at the next start: restart the server. Until then nothing
  is written over it, so what happens on the server meanwhile is not kept. With
  `Engine = mysql` the file is only the cache and the next start reads the shared database.
  Only a copy that `/storage backups` lists is restored. A restore is refused while a full
  write or a journal write is running, and no full write starts while it runs; try again in a
  moment.
- **The end of the script waits for nothing for long.** A question to Steam, a connection to
  MySQL or a search still running are stopped. If a thread of AntiFake still runs after the
  waits (a disk that hangs, a network that does not answer), the library stays loaded until
  the server restarts - unloading it under a running thread would crash the server - and the
  log says so; until that restart AntiFake answers only "The server is shutting down.".
- **From the server folder to nickreg.** Older versions kept `antifake.dat` in the server
  folder. When `DatabaseFile` names a folder that has no database yet, the first start moves the
  old file there, with its journal, its `.bak`, its copies (and any `.replaced-<date>` files,
  into `nickreg/backup`) and the trace log (to `logs/antifake/trace.log`) - moved, not
  copied, so the journal still fits its file, and nothing is deleted. The console and the log
  say what moved. If `nickreg` already has a database, the old file is left alone and the console
  says it is not used.

**The log.** `logs/antifake/antifake.log` keeps what AntiFake says in the console - the database
read and written, new players and names, corrections, accounts tied to others, script errors -
and every command an admin gave it, with the admin's name, one dated line each. So it holds names
of players with the numbers of their accounts, and whatever the admins typed, addresses included:
a player who asks for their data to be removed is in it too
([Forgetting an account](#forgetting-an-account), step 7). The lines are written by a thread of
their own, never by the game thread. When a month ends its file becomes `antifake-YYYY-MM.log`
and a new one begins. `LogKeepDays` under `[Diagnostics]` deletes such a month once it ended that
many days ago, and the log says so; a line then lives that long and one month at most. 0, as it
comes, keeps every month. The other logs have no such term: `trace.log` is for the time you look
for a fault (`Trace = 1`) - delete it after that - and the same lines of the console stay in
`logs/consolelog-*.txt` of the Soldat server.

---

## MySQL

```ini
[MySQL]
Engine = local                ; local | mirror | mysql
MysqlHost =
MysqlPort = 3306
MysqlDatabase = soldat
MysqlUser =
MysqlPassword =               ; with a space at the start or the end: in double quotes
MysqlServerId = 1             ; every server of one database needs its own number
MysqlMinutes = 60             ; mirror: how often the copy is written
SyncSeconds = 3               ; mysql: how often the changes are exchanged
MysqlCodepage = 1250          ; the code page of the player names: 1250, 1252 or 65001
SharedSearch = 0              ; mirror: 1 = the searches look into the other servers' copies too
SharedLinks = 0               ; mirror: 1 = so does what ties accounts together
```

**The best choices are `Engine = mysql` - several servers sharing one live database - or
`Engine = local` - one server, the file alone.** `mirror` only makes a copy for a website to
read, or lets servers that keep their own files search each other; it is not a shared database
of its own.

- `local` - the file alone.
- `mirror` - the file is the database, and every `MysqlMinutes` (and on `/storage mirror`) a whole
  copy goes into `af_profiles`, `af_other`, `af_visits`, `af_steam`, `af_links`, `af_geo` and
  `af_meta`, for a website. The copy is one transaction: a website never sees half of it. The
  tables are made on the first run; a table that is already there gets the columns it lacks.
  At start **the newer of the two is read**: the copy in MySQL when the file is missing or older
  than it (a new machine, a lost disk), otherwise the file. The times are compared in UTC
  (`af_meta.written_utc`), so summer time never decides. A file that cannot be read is put aside
  as `antifake.dat.unreadable-<date>` (never deleted) and the copy is read instead. After reading
  the copy the file is written from it at once, so the two agree again. The console says what
  was read and why. A copy that fails (the database is down, a wrong password) is tried again
  after 1, 2, 4 ... minutes, at most `MysqlMinutes` apart; `/storage` shows the last problem.
- `mysql` - **one database for every server**, below.

### Engine = mysql: one database for every server

All servers of the database work on the same accounts: a player who joins one of them is known
on all of them, with every name, Steam account, computer and address any of them saw, the
visits and places, what Steam says and the decisions of the admins. More servers, more to find
a player by - and, from every start on, the same account number everywhere. An account keeps
its number while a server runs, so one that came in since the start may carry another number
on each server until their next start.

- **Nothing waits for the database.** Every server keeps all of it in memory, as with the file:
  a join, a search and a list read memory. A thread of its own exchanges the changes every
  `SyncSeconds` (3); the game thread never waits for it. After an exchange that failed the next
  one waits longer, up to a minute, and the console says when the database stops answering and
  when it answers again.
- **Nothing is overwritten.** What changed on a server goes in as a three-way merge: the thread
  locks the row, reads what the others wrote, puts this server's changes since the last exchange
  on top and writes the result. Logins and play time of several servers add up, a new name,
  computer or address joins the others, visits are put together, and what the cleanup of one
  server throws away goes on the others too, unless it was used there since. The writers take
  turns on one row of `af_db_meta`, so any number of servers can write at once. Of two decisions
  of the admins about one pair, of two lookups of one address and of two answers of Steam about
  one account, the newer one stays.
- **The clocks.** Newer means by the clock of the game server, so every server of one database
  needs the same time zone and a right clock. On Linux a running server keeps the offset it
  started with: restart the servers after the clocks have changed for summer or winter time.
- **New players.** A player new on two servers at once becomes one account the way a join finds
  one on a single server: through the Steam account, or - when the database does not know it -
  through the computer of an account without Steam (the database compares the Steam account and
  the computer an account uses now).
- **The first start of a server** brings its file along: an account whose Steam account (or,
  without one, whose computer) the database knows is joined to it, every other account gets a
  number of the database; the first server keeps its numbers. From then on every start reads the
  database.
- **Without the database** a server works from its file and sends what it collected once the
  database answers. Which account here is which in the database, and what has not gone in yet,
  is kept beside the file (`antifake.shared`), so a restart without the database loses nothing.
  A server that has not joined yet works from its file alone until a start when the database
  answers. If `antifake.shared` is missing when the database is reached again - deleted, or
  belonging to another copy of the database - a server that has joined before takes the
  database as it is: what changed here without it is not merged in. The file it had stays beside
  the new one as `antifake.dat.replaced-<date>`, with its journal, and the console says so.
- **A copy of the database put back:** the running servers notice it, stop exchanging and tell the
  admins. Start them again one after another, first the one that ran longest after the copy was
  made: the accounts made after the copy go back into the database from the files of the servers,
  under their old numbers. What older accounts gained after the copy stays as it is in the copy.
- **Two running servers with one `MysqlServerId`** would not see each other's changes. The one that
  started first notices the other, stops exchanging and tells the admins: give each server a number
  of its own and start both again.
- **The file** stays a cache: every start with the database writes it again. A file that cannot
  be read is put aside (never deleted) and written again from the database.
- `SharedSearch`, `SharedLinks` and `/storage mirror` belong to `mirror`: with `mysql` every
  account of every server is here already. `/storage` shows the exchanges and the last problem.
- **Tables:** `af_db_profiles` (`id`, `name`, `steam`, `computer`, `address`, `last_played` and
  `time_played` for a website; the whole account in `data`), `af_db_verdicts`, `af_db_geo` and
  `af_db_meta` (since 2.2.0 also with `format` and `retired_<id>`, since 2.6.0 with `run_<id>`, the
  number of the run of each server); for a website
  `af_web_servers`, `af_web_requests` and `af_web_shared` ([A website](#a-website)).
- `source_dll/tests/afshared.pas` runs two servers in one process against a database of your
  own, a restart without the database and a file that cannot be read included;
  `source_dll/tests/afweb.pas` adds a website, a server of 2.1.1 and forgetting an account.

### Forgetting an account

For a player who asks for their data to be removed. An admin does it in the game or in the console
of the server, with every `Engine`:

- `/af_forget #N` shows the account and a code: its name and Steam account, its first and last game
  and how much it holds. `/statusa <name>` has the number. Names repeat: check by the Steam account
  and the last game that this is the player. Nothing is changed yet.
- `/af_forget #N <code>` removes it. An account that changed since it was shown is refused: look
  again. So is one that is playing on this server and, with `Engine = mysql`, one that played on
  any server in the last 10 minutes, and any account in a run that started without the shared
  database.

The account then holds nothing (no name, Steam account, computer, address or visit), the decisions
of the admins about it are taken back, and the places of the addresses only it had are gone. It
leaves the database of this server, the `.bak`, the journal and every copy in `nickreg/backup`; an
older copy may have it under another number, so it is looked for there by its Steam account and its
computers. With `Engine = mysql` the next exchange takes it out of the shared database and every
other server follows: its file with its next two full writes, its copies as newer ones come. With
`Engine = mirror` the next write of the copy in MySQL leaves it out. With `local` and `mirror` the
number goes to the next new player, with `mysql` to nobody.

You hear when it is done and what still holds the account: a copy that could not be written again,
files that were set aside, the other servers, the logs. Step 7 below has the whole list, and what to
do when an older copy is put back. The log says that account `#N` was removed and by whom, not who
it was; what the first line shows in the console of the server stays in the log of the console.

With `Engine = mysql` the same can be done while no server runs, with a tool of its own (the SQL
below works for a database of 2.1.1 servers as well):

1. Find the account and its number in the database (`N`): `/statusa <name>` shows `Account #N`.
   An account that came in since the last start of the servers may have another number in the
   database: `/statusa` (2.2.1) shows it as `(database #N)` - take that number - or says
   `(not in the database yet)`: wait for the next exchange. After a start of every server the
   number of the game is the number of the database. Never take a number a server of 2.2.0 shows
   while the servers run.
2. Take a dump of the database.
3. Stop every game server the ordinary way, with the database running: each sends its last
   changes then. A server that stopped with a change of that account it had not sent sends it at
   its next start - then do steps 4 and 5 again.
4. Look at the account: `afforget --settings scripts/AntiFake-Extended/settings.ini --account N
   --dry-run` shows its name and what it holds, its Steam account, its last game and the version
   of its row, and changes nothing. Names repeat: check by the Steam account and the last game that
   this is the player.
5. Confirm with that version: `afforget --settings scripts/AntiFake-Extended/settings.ini
   --account N --version V` does it, in one transaction, only while the row still has the version
   the preview showed (a changed row is refused: look again): the row of the account becomes
   the empty account of the library (no name, Steam account, computer, address, visit or Steam
   data), every decision of an admin about it is taken back at the time of the database, and both
   get the next number of the database. The password is never printed. It refuses while a game
   server may still run: one seen in `af_web_servers` or one that changed accounts in the last 10
   minutes (both by the clock of the database; a server whose clock is behind the database's is not
   seen by the second), and one that joined the database but publishes nothing - a server before
   2.2.0, whose running the database cannot show. With every server stopped, wait the 10 minutes
   or repeat with `--force`; on a database of 2.1.1 servers only, `--force` is always needed. The
   tool is built in `source_dll` with `mkdir -p build/tools` (Windows: `mkdir build\tools`) and
   `fpc -Mobjfpc -Sh -O2 -Fu. -Fi. -FUbuild/tools -FEbuild/tools tools/afforget.pas`; on Linux i386
   add `-Pi386 -Tlinux` (and `"-Fu$FPCUNITS/*"` where `build.sh` needs `FPCUNITS`) and, with glibc
   2.34 or newer, `-k--defsym=__libc_csu_init=0 -k--defsym=__libc_csu_fini=0` (the start code of
   FPC 3.2.2 names two functions newer glibc no longer has). By hand, as the owner of the database
   (`:id` is N + 1): first the preview,
   `SELECT id, name, steam, last_played, version FROM af_db_profiles WHERE id = :id;`, then with
   the version it showed (`:version`):

```sql
START TRANSACTION;
SELECT value INTO @seq FROM af_db_meta WHERE name = 'seq' FOR UPDATE;
UPDATE af_db_profiles
   SET data = UNHEX(REPEAT('00', 341)), name = '', steam = NULL, computer = '', address = '',
       last_played = NULL, time_played = 0, version = version + 1, seq = @seq + 1,
       updated_by = 0, updated_at = NOW()
 WHERE id = :id AND version = :version;
-- one row changed: go on; none: the account changed since the preview - ROLLBACK and look again
UPDATE af_db_verdicts
   SET verdict = 0, decided_by = 'forget', seq = @seq + 1, updated_by = 0,
       decided = GREATEST(decided + 1e0 / 86400, TIMESTAMPDIFF(SECOND, '1899-12-30', NOW()) / 86400e0)
 WHERE a = :id OR b = :id;
UPDATE af_db_meta SET value = @seq + 1 WHERE name = 'seq';
COMMIT;
```

   A decision is taken back as a decision of now: every server sends the decisions of its file
   again at its next start, and of two with the same time the one sent last stays - a decision
   taken back at its old time would come back.
6. Start the servers. Each reads the database as it is: `/statusa #N` shows an empty account. Its
   number is never given to anybody else; the player gets a new account at the next join.
7. What is left, on every server that used this database (`/af_forget` has done the first two on
   the server it was typed on). Delete files only while that server is stopped (step 3):
   - `nickreg/backup/antifake-*.dat`, its copies: they go as newer ones come (`BackupKeep`). With
     `BackupHours = 0` no newer ones come, and the old ones stay until you delete them.
   - `nickreg/antifake.dat.bak`: a full write keeps the file it replaces, so the first one after
     the start sets the old file aside there, the data included. It goes with the next full write
     (`/storage save` brings that one forward).
   - `nickreg/antifake.dat.replaced-*` and `antifake.dat.unreadable-*`, each with its `.jrn`:
     files set aside by a restore, because they could not be read, or because the shared database
     took their place. Nothing deletes them.
   - `logs/antifake/`, all of it: names with the number of the account, accounts tied to it, and
     the commands of the admins with the names and addresses they typed.
   - `logs/consolelog-*.txt`, the logs of the Soldat server itself: what AntiFake says in the
     console, and the name, the address and the computer of every join. AntiFake never touches
     these files.
   - After an earlier `Engine = mirror`: the rows of that server in `af_profiles`, `af_other`,
     `af_visits`, `af_steam`, `af_links` and `af_geo`. Delete them by `server_id`, and only when
     the server does not use `mirror` any more.
   - The dumps of the database and the copies of the whole server, until they expire: a restore
     of an older one brings the data back, so keep the date and the number of the account, and
     remove it again after that.
   - After the tool, the places of the addresses in `af_db_geo`: they name nobody and go after
     `GeoKeepDays`.

### Both

**No client library is needed.** AntiFake speaks the MySQL protocol itself, so the 32-bit
server talks to any MySQL or MariaDB - 32- or 64-bit, on the same machine or another one -
without `libmysql.dll` or `libmysqlclient.so`. It was tested against MySQL 8.4 and MariaDB
11.4: every table, every read of the mirror, the shared database, and the login methods servers
use - `caching_sha2_password` (the MySQL 8 default, including the first login after a server
start, when the password is sent encrypted with the server's RSA key) and
`mysql_native_password`; `sha256_password` is spoken as well. A server key over 8192 bits, or with
an exponent over 4 bytes, and an answer over 64 MB are refused.

**The key of a database on another machine.** That RSA key keeps the password from somebody on the
way only when AntiFake has it already: whoever answers in the place of the database could send his
own. So a database on this machine (`127.0.0.1`, `localhost`) is asked for its key, and for one on
another machine `MysqlServerKey` has to name it: copy `public_key.pem` from the data folder of
MySQL to the game server by a safe way (`scp`, not the connection to the database) and write its
path there. Without it a login that needs the key is refused, and the start and `/storage` say what
to do. A user with `mysql_native_password` needs no key.

What it does not do: an encrypted (TLS) connection. A user created with `REQUIRE SSL`, or a
server with `require_secure_transport = ON`, refuses the login, and `/storage` says so. The
data (names, addresses, computers of the players) goes over the network as plain text: reach a
database on another machine only through a VPN or an SSH tunnel. MariaDB's
`ed25519` method is not supported either; give that user `mysql_native_password`.

The text in the tables is UTF-8. Player names arrive in the code page of the players' Windows;
`MysqlCodepage` says which (1250 for Central Europe, 1252 for Western Europe, 65001 for names
that arrive as UTF-8; any other number reads them as Latin-1). Values are sent as hex
literals, so no name a player chooses can change a statement. With 1250 AntiFake also keeps
the places and the Steam names in that code page, so their Polish and Czech letters show in the
game; with any other value it keeps them in 1252 and writes such a letter as a plain one.

**Several servers with `Engine = mirror`, more to search.** Servers that share one database
(each with its own `MysqlServerId` and `Engine = mirror`, so its copy is there) can look into
each other's copies - more servers, more names, computers and addresses to find a player by. Both
switches are off by default:

| Switch | What it adds |
| :-- | :-- |
| `SharedSearch = 1` | `/af_search`, `/searchall` and `/checkd` list the matching accounts of the other servers under the results of this one |
| `SharedLinks = 1` | `/statusa`, `/checkp` and `/multi <name\|#id>` list the accounts of the other servers that share a Steam account, a computer or an address with this one (`/checkp n` compares the names) |

An account of another server shows as `S<its MysqlServerId> #<its number there>`, with its name,
when it was last seen and what matched; its addresses stay with the admins, as here. The other
servers are asked on the worker of the search, never by the game, and what they hold is as old
as their last copy (`MysqlMinutes`). Those accounts are only listed, never taken into this
server's database, and the `p` form picks rows of this server only. `/smartsearch`, the visits
and the places stay this server's.

`ON DUPLICATE KEY UPDATE col = VALUES(col)` draws a deprecation warning on MySQL 8.0.20 and
newer; it is kept on purpose, because the alias form that replaces it does not exist in MariaDB.

---

## A website

With `Engine = mysql`, AntiFake 2.2.0 works with a website beside the shared database (ZitroStats
has one): every game server publishes its state and takes the requests a website leaves for it.
The website never writes an account or a decision itself - it reads, and asks; the game server
checks every request as it would check its own `settings.ini` or an admin's `/multiset`.

```ini
[Website]
WebState = 1                  ; publish the name, the port, settings.ini (no secrets), a status
WebSettings = 0               ; 1 = a website may change the 33 settings of its list
WebVerdicts = 0               ; 1 = a website may decide about two accounts
WebRetentionFloor = 30        ; how long data is kept: 0 or at least this many days (1-3650)
WebCommands = 1               ; commands typed in the chat of ZitroStats: 0 none, 1 players, 2 also admins
```

**What a server publishes** (`af_web_servers`, one row per `MysqlServerId`): its version, the
layout of an account (`data_format`), `MysqlCodepage`, when it started and when it was seen last
(by the clock of the database), and how long it keeps the data (`retention`). With
`WebState = 1` also its name and port, `settings.ini` as JSON - the hash of the file, every
setting a website may change with its range, built-in value and value, the rest only to show,
`[Website]` twice (`website` as the file says it, `website_in_use` as the server uses it: a change
of `[Website]` needs a new start, and a request is held to the floor in use), and `MysqlUser`,
`MysqlPassword` and `SteamApiKey` only as "set" or "not set" - and a short status
(accounts, exchanges, requests, the limits in effect). The whole row goes in at the start and
after every change, then `seen_at` and the status every 30 seconds. `WebState = 0` publishes only
what the other game servers need: the version, the limits and when it was seen.

**Requests** (`af_web_requests`). A website adds a row; the server it names (`server_id`, or 0
for any one server that may do it) takes it at its next exchange, checks it and answers in the
same row: `done: ...`, `refused: ...` with the reason, `failed: ...`, or `unknown: ...` for one a
server took and stopped before it answered (an answer the database did not take is written again
at every exchange, and a decision taken just before a stop is answered by the last exchange of
the stop). A request no server took within an hour is refused as expired - one for a server that
has not been seen for an hour (stopped, retired, before 2.2.0, a number no server has) by any
other server of 2.2.0: `refused: expired: game server N does not answer`. Every request is in
`logs/antifake/antifake.log` with the name of the admin (`web:<name>`); a change of
`settings.ini` is told to the admins in the game as well.

| `kind` | What it does | Taken by |
| :-- | :-- | :-- |
| `settings` | changes settings of one server: a line `Section.Key=value` each (`Section.Key` alone: back to the built-in value), with the hash of the file the website showed | that server, with `WebSettings = 1` |
| `shared` | how long every server keeps the data: `AddressDays`, `MaxAddresses`, `NameDays`, `HwidDays`, `VisitKeepDays`, `VisitKeepCount`, `GeoKeepDays`; `forget=Section.Key` takes such a value back | a server with `WebSettings = 1` |
| `verdict` | `a=<row>;b=<row>;verdict=same\|family\|ignore\|clear` - rows of the database, the number in the game + 1; answered once the decision is in the database | a server with `WebVerdicts = 1` that knows both accounts |
| `retire` | `server=<MysqlServerId>`: a server that is gone stops counting for the limits | a server with `WebSettings = 1` |

A change of `settings.ini`: the server reads the file again and compares the hash, checks every
value the way the file is read (the list of 33 settings, the ranges, the floor), keeps the old
file in the backup folder (`antifake-settings-<date>-<time>-<number>.ini`, the newest 20), puts
the new one in place of the old in one step, and uses the new values at once - no `/recompile`.
Comments, the order of the lines and their ends stay as they were. At most 30 changes and 300
decisions an hour, 16 KB a request. Nothing else of `settings.ini` - the database, the commands,
the colours, the Steam key, `[Website]` itself - can be changed from a website. A value of the
list changed in the file by hand since the start comes into use with the next change from the
website; the log and the admins are told which (`... are in use as well: ...`).

- **The rights of the file.** On Linux the new file gets the rights and the group of the old one,
  and its owner where the game may give it: a file `root:soldat 640` becomes `soldat:soldat 640`,
  since only root may give a file away (the group stays, or nothing is written). On Windows the
  new file gets the rights of its folder. A `settings.ini` that is a link becomes a file of its
  own. Keep the file and its folder writable for the game only.
- **The copies are secrets.** Each copy is the whole old file, with `MysqlPassword` and
  `SteamApiKey`: on Linux only their owner may read them (600), on Windows they have the rights
  of the backup folder. Keep `nickreg/backup` where nobody else can read it, leave it out of what
  you share, and delete the copies after a password or the key changes.

**The limits in effect.** What the cleanup of one server throws away goes on every server, so with
`Engine = mysql` no server cuts by its own `settings.ini` alone. For each of the seven settings
above the server takes the value that keeps the most - 0 (for ever, or no limit) wins, otherwise
the larger number; `VisitKeepCount = 0` counts as 200 - from its own file, from every other
server that joined the database and published its limits, and from the values a website set for
every server. A longer limit on one server is in effect on all of them at once; a shorter one only
once every server has it. A server that joined but published nothing - a server of 2.1.1, or one
that has not started with 2.2.0 yet - holds every cut until it does or is retired; so does one
whose row went quiet for 5 minutes while it still changes accounts a minute later (it went back
to an older version: the limits it left are not its own any more). The first cleanup of a run
waits for the first exchange with the database, and a run without the database cuts nothing.
**A server of 2.1.1 cuts by its own `settings.ini` all the same**, and what it cuts goes to every
server: the limits in effect only hold the servers of 2.2.0 back. While one runs, give its file
the longest values of all; better, bring every server of a database to 2.2.0 at once.
`/storage` says what is in effect, or why nothing is cut. A value a website set for
every server (`af_web_shared`) is written into the `settings.ini` of every server with
`WebSettings = 1` at its next exchange - also of one that was off for a week, or came back with an
old file; a server with `WebSettings = 0` keeps its file, and the limits in effect protect the data
all the same.

**Retiring a server.** A server that is gone for good would hold every shorter limit for ever. A
`retire` request takes it out of the count - only a server that joined, has not been seen for 7
days and has not changed an account for 7 days. One that starts again counts again by itself (if
the first try fails, at every exchange until it works). **Retire only a server you know is
stopped:** a server of 2.1.1 publishes nothing, so one that runs while nobody plays on it for 7
days looks gone - retired, it no longer holds the cuts of the others back, and the longer limits
of its file are not protected. A server that goes back to 2.1.1 leaves the row of its last run
behind: delete it, `DELETE FROM af_web_servers WHERE server_id = N`, and the others hold their
cuts at once, not only once it has changed accounts.
Without the delete, the others go only by what they see while they run: one of 2.2.0 that
restarts starts watching again from scratch, and its first cleanup may still cut by the limits of
that old row. Rarely, a server that could not finish an exchange for a few minutes holds its cuts
after another one stopped normally (its log then asks whether that one runs a version before 2.2.0
again); a restart of either ends it.

**The mark of the server in a visit.** A visit keeps which servers saw it (`MysqlServerId` 1-16,
one bit each) in two bytes the record of a visit had free: the file, the journal and the
database keep their layout, and 2.1.1 reads them as before. `mirror` has no column for it, and a
visit a server of 2.1.1 went on with may lack the bit of that server.

**Switch on `WebSettings` and `WebVerdicts` only where nobody else can reach the database.** The
connection has no TLS (see MySQL): only with the database on the machine of the game servers, or
behind a VPN or an SSH tunnel. Whoever can add a row to `af_web_requests` - the website, or
somebody who took over an account of it - can, with `WebSettings = 1`, shorten how long every
server keeps the data down to the floor (once every server has the value, the next cleanup
deletes what is older, for good), switch the look-ups of `[Geo]` on (the addresses go to
ip-api.com), let every player see the links and the visits of the others (`PlayerMulti`,
`PlayerVisitsOf`, `PlayerProfiles`, `PlayerSearch` = `all`) and retire a server; with
`WebVerdicts = 1` decide about 300 pairs of accounts an hour (`ignore` hides a pair from
`/multi`); and fill the table with requests (each exchange looks at 20 and expires at most 1000
old ones, but sorts every open one). So: leave both at 0 unless you need them; set
`WebRetentionFloor` to the shortest time you would ever accept (365 keeps a year whatever the
website asks); let only the admins of the game into the panel, and ask for the password again
before a value for every server or a retirement; read the log (`website: web:<name> ...`), where
every request is; and take a change back from the copy in the backup folder. Give the website an
account of its own that reads the state and adds requests, never the account of the game
servers:

```sql
GRANT SELECT ON soldat_antifake.af_web_servers TO 'website'@'localhost';
GRANT SELECT ON soldat_antifake.af_web_shared TO 'website'@'localhost';
GRANT SELECT, INSERT ON soldat_antifake.af_web_requests TO 'website'@'localhost';
```

The tables are made by the first game server of 2.2.0 that starts (its account already may:
`CREATE`, `INDEX`, `ALTER`); the rights can be given only after that. A website that also shows the
accounts reads `af_db_profiles`, `af_db_verdicts`, `af_db_geo` and `af_db_meta` with an account
that may only read them; the row `format` of `af_db_meta` (6) says which layout `data` has.

### Commands in the chat of ZitroStats

Since 2.7.0 the commands of AntiFake can be typed in the chat of the ZitroStats website (7.30.0 and
later), with the same answers, colours and columns as in the game. This part needs no database and
works with every `Engine`: the worker of the website runs beside the game server and hands a command
over as a file in the folder of the script.

- `WebCommands = 0` - nobody's commands. `1` (the default) - those of the players, as far as
  `[PlayerCommands]` lets them ask. `2` - also those of the admins, for whoever the website knows as
  an admin; every such command is written to the log with their name and `(website)`. Their answers
  show addresses and computers in full, as in the game, also where the panel of the website masks
  them.
- **The answer is only for the one who asked**, also after `!`: unlike the commands of ZitroStats,
  nothing of AntiFake ever stands in the chat for everybody.
- **"Your account" is the one used on the website.** ZitroStats names its SteamID or, without one,
  its computer, and AntiFake looks for its own account of it. A Steam account that only shares the
  computer is not taken for theirs.
- `/af_next`, `/af_prev` and `/af_page` go on in the last list of the same person, and since 2.7.1 the
  window of an answer opens any page of a list at once.
- `HeavyCooldownSeconds` and `MaxListsPerSecond` hold as in the game; the pause between two commands
  is the one of the website.
- `/af_forget` and `/storage restore` stay in the game and in the console of the server.

For those who write a website of their own: `webcmd.json` in the folder of the script lists the
commands, `webcmd-<id>.txt` is a request and `webcmd-<id>.ans` its answer; the head of
`source_dll/af_webcmd.inc` says what is in them. A request has to come from the user the server runs
as, and it is thrown away when it is older than a minute.

---

## Colours

Every colour AntiFake writes is a setting, so the output can match the rest of your server.
They live in `[Colors]` in `settings.ini`, written as `RRGGBB` (a `#`, a `$` or a `0x` in
front is allowed).

| Setting | Default | Where it is used |
| :-- | :-- | :-- |
| `ColorMain` | `F0E68C` | the headings of the tables and the ordinary lines |
| `ColorInfo` | `87CEEB` | the frames and the "looking for..." lines |
| `ColorData` | `C0C0C0` | the rows of a table and the legends |
| `ColorWarning` | `FFD700` | something the admin should notice |
| `ColorError` | `FF6347` | something went wrong, or a very high multi-account score |
| `ColorGood` | `66CC66` | the "joined from ..." line, and the news that a write or a copy is done |

A value that is not a hex number up to `FFFFFF` is counted with the values out of range in the
line at start, and the built-in colour is used, so a typo never leaves the output unreadable.
Write all six digits: `FFF` is read as `000FFF`, a dark blue.

---
## Every setting

`settings.ini` has a comment above every line. The sections are:

| Section | What is in it |
| :-- | :-- |
| `[General]` | the database file and how often it is written |
| `[Storage]` | the journal, the copies and how many are kept |
| `[Commands]` | which events the script listens to (`AdminCommands = 0` leaves out the admins in the game; the server console and the remote admin always work), the flood limits, lines per tick (1-10) |
| `[PlayerCommands]` | what a player may ask with `!` |
| `[Colors]` | the colours of everything AntiFake writes |
| `[Diagnostics]` | the trace (`logs/antifake/trace.log`), and how long the log is kept (`LogKeepDays`) |
| `[Geo]` | locating addresses |
| `[Visits]` | the visit log, and how many rows `/lastvisits` and `/lastvisitors` show |
| `[MultiAccounts]` | the score, the thresholds and the limits |
| `[Steam]` | the Steam Web API |
| `[MySQL]` | the engine: the file alone, a copy in MySQL, or one database for every server |
| `[Retention]` | how long the data is kept |
| `[Website]` | a website beside the shared database: what a server publishes, and whether it takes changes and decisions |
| `[Rights]` | commands of the admins for moderators and admins named by their SteamID |

---

## Building from source

The source is in `source_dll`. FPC 3.2.2, 32-bit, because the Soldat server is 32-bit.

```
build.bat            Windows, the normal build
build.bat debug      with range, overflow and object checks
sh build.sh          Linux, the same two
```

On Linux it takes the official `fpc-3.2.2.i386-linux.tar` (it has every package the library
uses; the i386 packages of Debian and Ubuntu do not), `binutils` and the 32-bit C library files:

```
sudo apt-get install binutils libc6-dev-i386 curl
wget https://downloads.sourceforge.net/project/freepascal/Linux/3.2.2/fpc-3.2.2.i386-linux.tar
tar xf fpc-3.2.2.i386-linux.tar && cd fpc-3.2.2.i386-linux && sudo ./install.sh
```

`build.sh` first compiles a small library with the same units. When a package is missing it
names the unit and says how to get it (`Can't find unit DateUtils` means the packages of FPC are
not installed, or not in `fpc.cfg`). `FPCUNITS=/usr/local/lib/fpc/3.2.2/units/i386-linux sh build.sh`
reads the packages from that folder whatever `fpc.cfg` says.

The scripts compile into `source_dll/build/` and copy only the finished library next to the
script. The MySQL part is always in it and needs nothing else on the server. `clean.bat` /
`clean.sh` remove `build/`. On Linux the new library goes in under a temporary name and is
renamed over the old one, so a running server keeps the library it loaded (a copy written over
it would change its code under the server and crash it) and takes the new one at its next start
or `/recompile`. `PIC=1 sh build.sh` builds position independent code, for a system with SELinux
or PaX that refuses a library with relocations in its code (`TEXTREL`).

On Linux an error inside the library's own code (a signal such as `SIGSEGV`) is not caught by
its error handling the way Windows catches it: it ends the server. Please report one with the
last lines of `logs/antifake/trace.log` (`[Diagnostics] Trace = 1`).

The programs in `source_dll/tests` test the library without a game server: `aftest`,
`afstress`, `afconv`, `aflint` and `afexamples` on their own, `afcore` on its own on Windows
and Linux alike, `afmysql` (the mirror), `afshared` (two servers on one database), `aflinks` (the
ties of made-up accounts, for a website that counts them itself) and `afweb` (a website) against
a MySQL or MariaDB of your own. `affixture` writes the fixtures of the
account format into `source_dll/tests/fixtures`: made-up accounts and places as the database
holds them, each with every field described, and the answers of the functions that compare
names and accounts and convert code pages - for a reader of the records in another language,
the same bytes on Windows and Linux. They build into `build/test`; the top of each file says
how to build and run it. `source_dll/tools/afforget.pas` is the tool of
[Forgetting an account](#forgetting-an-account). On Linux i386 the SHA-1 of the MySQL login
comes from `mwp_sha1.pp`, the SHA-1 unit of the FPC packages in plain Pascal (`COPYING.FPC`).

---

## Troubleshooting

**The script will not start: `Invalid External`.** The path to the library contains a space.
The folder has to be `AntiFake-Extended`, not `AntiFake Extended`.

**The server stops answering.** The script prints no trace of its own. `[Diagnostics] Trace = 1`
writes every step of a login, of a correction and of a lookup of a place to
`logs/antifake/trace.log`, with times, so
the last line says where it stopped. (`logs/antifake/antifake.log`, the events and the admin
commands, is always written.)

**Changes to `antifake.pas` have no effect.** The server runs `antifake.psb`, the compiled script
of the old version: delete it and restart the server.

**`/steam` says nothing comes back.** `/steamstatus` says why: no curl, no answer in time, Steam
refusing the key, or an answer that is not data.

**The database could not be read.** Nothing is written over it and nobody gets an account; every
admin in the game hears it once, and every command but the help and `/storage` says so.
`/storage` has the reason. A file that another program holds (a copy being made, a virus scan) is
tried again for two seconds first; when it stays closed, let it go and restart. When the content
is broken, put a copy back with `/storage restore <name>` (the names are in `/storage backups`),
or move the file aside and rename `nickreg/antifake.dat.bak` to `nickreg/antifake.dat`; then
restart. With `Engine = mysql` the start reads the shared database instead when it can, and puts
the file aside by itself; so does `Engine = mirror` with its copy, but only for a broken file - one
that is only held is newer than the copy, and is left where it is.

**MySQL: `Access denied`.** The user, the password or the host part of the user (`'user'@'%'`
or `'user'@'localhost'`) do not match; the same login works in `mysql -h <host> -u <user> -p`.

**MySQL: "wants the password method ...".** The user was made with a method AntiFake does not
speak (MariaDB's `ed25519`). `ALTER USER ... IDENTIFIED WITH mysql_native_password BY '...'`
(MariaDB: `IDENTIFIED VIA mysql_native_password USING PASSWORD('...')`) fixes it.

**MySQL: the login is refused although the password is right.** The user or the server insists
on TLS (`REQUIRE SSL`, `require_secure_transport`); AntiFake connects without it.

**MySQL: "the login needs the key of the database server".** The database is on another machine,
its user logs in with `caching_sha2_password` or `sha256_password`, and `MysqlServerKey` is empty:
copy its `public_key.pem` to the game server and name the file there ([Both](#both)), or give the
user `mysql_native_password`.

**`/storage`: "trimming paused: server N has not published its limits".** Server N joined the
shared database but runs AntiFake before 2.2.0, or has not started since, or went back to an
older version (the log says `server N changes accounts but has not published its limits`):
nothing is cut until it publishes its limits. Bring it to 2.2.0 and start it, or - if it is gone
for good and stopped - retire it ([A website](#a-website)).

**`/storage`: "trimming paused: settings.ini has no valid value for ...".** A retention key of
this server's settings.ini is empty, wrong or mistyped (`AddressDays (AdressDays is not a key)`).
Write a valid value and read the settings again (or start the server); until then nothing is cut,
and an account keeps at most 200 visits.

**`/storage`: "trimming paused: Engine = ... is none of local, mirror, mysql"**, "MysqlServerId =
... is not a number" or "settings.ini cannot be read". The run works on its file alone
([Installation](#installation)): fix the line or the rights of the file and start the server again.

**Shared database status "paused: the database went back".** The newest change of the shared
database is older than what this server had read already - a copy of the database was put
back. Nothing goes in or out, and the changes of this server wait beside its file; every admin in
the game hears it once, and the log has the numbers. Start every server again: each start sends
what waited and then reads the database whole.

**"cleanup: waits for the first exchange with the shared database".** With `Engine = mysql` the
cleanup runs only after this run has reached the database once; `/storage` shows why it has not.

**A table is wider than the console.** The game console shows far more than a player can type.
Every table AntiFake draws, `/multi` included, is 100 characters wide: a column of names is as
wide as the longest name on the list, up to 24 characters; a list of names (`/multi top`) or the
closest match (`/multi`) that would not fit is shortened with `...` instead. A line that would
still be wider - a long place, provider or host name - is cut at 98 characters and ends in
`..`. One answer is `MaxQueuedLines` (200) lines at most; a longer one ends with a line that
says it was cut there. Lower `ResultsPerPage` if the pages are too long.

---

## Changes in 2.8.0

Upgrading from 2.7.1: `python3 install.py <server folder>`, or replace `antifake.pas` and the
library together. `settings.ini` stays as it is; the new section `[Rights]` is empty without lines of
its own. The database file, the journal and the shared database keep their layout.

- **Commands of the admins by SteamID.** `[Rights]` names moderators and admins who are no admins of
  the server, and what each of the two may use ([Commands](#commands)). Only a SteamID Steam has
  confirmed counts.
- **With ZitroStats 7.32.0 or later** the people and the commands chosen in the panel of its website
  hold for AntiFake too, a minute after a change.
- **The help shows what the person may use**, not every command of the admins.
- **A script can install it the way you want:** `install.py --settings` also takes a file, the
  `settings.ini` of another server for example, and `--set` single values
  ([Installation](#installation)).

---

## Changes in 2.7.1

Upgrading from 2.7.0: `python3 install.py <server folder>`, or replace `antifake.pas` and the
library together. `settings.ini` stays as it is.

- **The head of a table says what it shows** - `Accounts that share an address with #12 Kowal
  (page 1/3)` instead of `AntiFake results` - on every page of it.
- **`/checkp` and `/checkd` that find nobody say what was compared**: how many addresses,
  computers, Steam accounts or names of which account, that nobody else has them, and what to ask
  next. `/checkd h #12` compares account 12, as `/checkp` does.
- **`/af help`, `/af search Kowal`, `/af visits 7d`** work like `/af_help`, `/af_search` and
  `/visits`.
- **On the website** (ZitroStats 7.31.0 and later) any page of a list opens at once, the words a
  command takes are offered while it is typed, and what was said before a search ("#12 is account
  12, the player named #12 is ...") stands in the answer too.

---

## Changes in 2.7.0

Upgrading from 2.6.0: `python3 install.py <server folder>`, or replace `antifake.pas` and the
library together. `settings.ini` stays as it is; the one new key, `[Website] WebCommands`, is 1
without a line of its own. The database file, the journal, the record of an account and the shared
database keep their layout: servers of 2.4.0 to 2.7.0 work on one database.

- **The commands can be typed in the chat of the ZitroStats website** (7.30.0 and later): those of
  the players, each answer only for the one who asked, and with `WebCommands = 2` those of the
  admins as well ([Commands in the chat of ZitroStats](#commands-in-the-chat-of-zitrostats)).

---

## Changes in 2.6.0

Upgrading from 2.5.0: `python3 install.py <server folder>`, or replace `antifake.pas` and the
library together. `settings.ini` stays as it is, there is no new key. The database file, the
journal, the record of an account and the shared database keep their layout: servers of 2.4.0 to
2.6.0 work on one database.

- **An installer.** `install.py` installs AntiFake on a server and upgrades it there, with a copy of
  what it replaces ([Installation](#installation)). ZitroStats is not needed.
- **Admins see a VPN at the join**, in the line that names the country: `(VPN)`, `(server room)`,
  or a ban on Steam of the last year. Players see the country alone, as before.
- **A copy of the shared database put back** no longer costs accounts: those made after the copy
  come back from the files of the servers under their old numbers, and no new player gets the
  number, and with it the account, of somebody else.
- **Two servers with one `MysqlServerId`** are noticed: the exchange stops and the admins are told.
- **A server that takes the shared database in place of its own file** keeps that file under a name
  of its own.

---

## Changes in 2.5.0

Upgrading from 2.4.0: replace `antifake.pas` and the library together. `settings.ini` stays as it
is, there is no new key. The database file, the journal, the record of an account and the shared
database keep their layout: servers of 2.4.0 and of 2.5.0 work on one database.

**A database on another machine may need one step.** A login that would have to send the password
with a key nobody has checked is refused now: that is so when `MysqlServerKey` is empty and the
user of the database logs in with `caching_sha2_password` (what MySQL 8 gives a new user) or
`sha256_password`. Copy `public_key.pem` from the data folder of MySQL to the game server and
name it in `MysqlServerKey`, or give the user `mysql_native_password` ([Both](#both)). With the
database on the same machine nothing changes.

- **`/af_forget #N`** removes an account for good when a player asks for it: from the database,
  from its copies and, with a shared database, from every server. It shows the account first and
  wants a code, and it says what still holds the data and until when
  ([Forgetting an account](#forgetting-an-account)).
- **A stop or a `/recompile` loses nothing** of the last seconds before it, also when a full write
  is running just then. A program that holds the journal for a moment (a backup) costs nothing.
- **A stop never hangs** on a shared database, a disk or a name server that does not answer.
- **Addresses**: `!checkd i` and `!geosearch` no longer help a player to find the address of
  somebody else.
- The library has 26 functions fewer. No script released since 2.1.1 calls one of them; one you
  wrote yourself may.

## Changes in 2.4.0

Upgrading from 2.3.0: replace `antifake.pas` and the library together (the script asks the library
for something 2.3.0 does not have). The old `settings.ini` works as it is; its one new key is
`LogKeepDays` under `[Diagnostics]`. The database file, the journal, the record of an account and
the shared database keep their layout: servers of 2.3.0 and of 2.4.0 work on one database.

- **A join waits for Steam**, at most 8 seconds, before the account is chosen, so the admins hear
  of the right one at once and nobody else's account gets the date of today. Meanwhile the own
  commands of the player say that Steam has not answered yet.
- **Two people on one computer** stay on their own accounts, also when a server joins a shared
  database: a player without Steam gets the account without Steam that played there last.
- **The decision of an admin about a pair** always goes to the right accounts of a shared
  database, and one that was taken back does not return after a restart. `/multiset` says why it
  refuses.
- **The notice about tied accounts** names them with `#` (`/multi #162`), and a `/recompile` does
  not repeat it. `/statusa` says "Looks like one person with" only for a pair the notice would
  name, `/multi strong` lists only pairs that reach both thresholds of a report, and two different
  nicks made of signs alone are no longer taken for one name.
- **A mistake in `settings.ini` deletes nothing**: a file that cannot be read, an unknown
  `Engine`, a `MysqlServerId` that is no number and a limit without a valid value or with its name
  mistyped hold the trimming; such a limit holds it on the other servers of the database as well.
  The first unknown keys are named. With `VisitCooldownMinutes = 0` every day begins a visit of
  its own.
- **What an admin has to know** - the database could not be read, a mistake in `settings.ini`, a
  shared database put back from a copy - is said in one line to every admin in the game. A
  database file another program holds for a moment is tried again, with `Engine = mysql` the
  shared database takes its place, and while there is none the commands say so instead of "No
  account found".
- **Answers**: a list is not lost when another command follows it, the next player on a slot never
  sees the list of the one before, and a search that failed says that it did. `/antifake` answers
  while the database is being read.
- **Hints and help** use the sign that works for the one who asks (`!af_next` for a player,
  `/af_next` for an admin). `/af_help` explains every command and form. `!steam`, `!locate` and
  `!af_status` with the name of somebody else are refused where only the own account may be asked
  about, and a nick nobody has any more points to `/searchall`.
- **Lists**: `/uniquevisits` and `/locations` show the last visit of a row, `/multi id` goes by
  the number of the account, `/searchall` shows the name it found, `!af_days` counts days of the
  calendar. A time may be `today`, `yesterday` or one day; a time or a sort that is none is
  refused with those there are; the line above a list says the time and the order, and one below
  what its numbers mean.
- **Nicks**: one put on just before leaving goes to the account as well, and two capital Polish
  letters side by side are kept in the visits.
- **Places and Steam** catch up after a short failure: the place of a player is asked about again
  during the visit, lookups that fail together pause the next ones once, and accounts Steam did
  not answer about are asked about again. A long problem in `/steamstatus` and `/storage` is shown
  to its end.
- **The log** keeps the current month; the months before are `antifake-<year>-<month>.log` beside
  it. `LogKeepDays` (0, for ever) removes those older than that. No line is lost when another
  program holds the file for a moment.
- The copy for a website counts the logins of an account under all its names.

## Changes in 2.3.0

Upgrading from 2.2.1: replace `antifake.pas` and the library together. `settings.ini` keeps its
keys, and the database file, the journal, the record of an account and the shared database keep
their layout: servers of 2.2.1 and of 2.3.0 work on one database.

- `!af_help <command>` explains one command within the reach of the one who asks.
- New for a player: `!af_days [7d|30d]` and `!af_balance`, about the own account only.
- New for an admin: `/af_pair <#a> <#b>`, `/visitstats coverage [7d|30d]`, `/storage retention`,
  `/storage preview visits` and `/steamstatus freshness`. They count from what the server holds in
  memory and change nothing.

## Changes in 2.2.1

Upgrading from 2.2.0: the new `antifake.pas` needs the library of 2.2.1 (it asks it for two new
things), so replace the two together; the script of 2.2.0 still works with the new library.
`settings.ini` keeps its keys, and the database file, the journal, the record of an account and
the shared database keep their layout: servers of 2.2.0 and of 2.2.1 work on one database.

- **A retention key with an empty or wrong value** (`AddressDays`, `MaxAddresses`, `NameDays`,
  `HwidDays`, `VisitKeepDays`, `VisitKeepCount`, `GeoKeepDays`) holds the trimming until it is
  fixed and names the key; it used to fall back to its default.
- **A shared database put back from a copy** pauses the exchange of a server of 2.2.1 until it
  is started again (see [Troubleshooting](#troubleshooting)).
- **Forgetting an account**: `/statusa` shows the number of the account in the shared database,
  and `afforget` takes the change only with `--version` from its `--dry-run`.
- **A file cut short** in one of its sections is refused like a file that cannot be read, and a
  file the system could not put on the disk does not take the place of the old one.
- **A correction after a join** takes out only the names the joins of that session added, and
  what a join left uncounted is counted once; the play time of a minute goes to the library in
  one call and waits whole when the library is busy; a visit begins when the play began.
- **Commands**: `/visits` and `/visitsof` refuse a time said wrong, `/visitsof` keeps the time
  after a country, `sort:time` sorts visits by their length, `/smartsearch` compares every
  account and keeps the best matches, and `/steam` says the bans are not known until Steam
  answers.

## Changes in 2.2.0

`antifake.pas`, the library and `settings.ini` go together (the script asks the library two new
things). The database file, the journal, the record of an account and the exchange of the shared
database keep their layout: servers of 2.1.1 and of 2.2.0 work on one database, and the ones of
2.2.0 hold their cuts until the 2.1.1 ones publish their limits or are retired. A server of 2.1.1
still cuts by its own `settings.ini`, for every server: bring the servers of one database to
2.2.0 together, or give the 2.1.1 ones the longest values meanwhile. A server taken back to 2.1.1
leaves its row in `af_web_servers`; delete it ([A website](#a-website)).

- **A website** (`[Website]`; tables `af_web_servers`, `af_web_requests`, `af_web_shared`;
  `Engine = mysql` only): the state of every server, changes of `settings.ini` that are in use at
  once, decisions about two accounts, values every server takes, retiring a server that is gone.
  Only the state is on by default (`WebState = 1`, `WebSettings = 0`, `WebVerdicts = 0`). See
  [A website](#a-website), also for why changes and decisions belong only behind a VPN or a tunnel.
- **The limits in effect** with `Engine = mysql`: no server of 2.2.0 cuts more than the one that
  keeps the most; the first cleanup of a run waits for the first exchange with the database;
  nothing is cut while a server of the database has not published its limits. This is the one
  thing existing code does differently, and it only ever keeps more. `/storage` shows what is in
  effect.
- **The demo recorder** of a server (`AutoRecord = 1`) no longer becomes a new account at every
  start; the cleanup empties the accounts it got ([Visits](#visits-and-where-people-play-from)).
- **Places** with `Engine = mysql`: a place nobody looked up for `GeoKeepDays` goes out of
  `af_db_geo` as well, unless another server looked it up since.
- **The mark of the server** in a visit, in two bytes the record had free.
- **`af_db_meta`** gets the rows `format` (6, the layout of an account) and `retired_<id>`.
- **Forgetting an account:** `source_dll/tools/afforget.pas` and the steps under
  [Forgetting an account](#forgetting-an-account).
- **The MySQL login from Linux:** the fix the Linux library of the servers has had since
  2026-11-28 is in the source now. On Linux i386 the SHA-1 of the login comes from
  `source_dll/mwp_sha1.pp` - the SHA-1 unit of the FPC packages in its plain Pascal form (licence:
  `COPYING.FPC`) - instead of the i386 assembler form of the `sha1` package, and the second hash of
  `mysql_native_password` is taken from the bytes of the first. `build.sh` no longer asks for the
  `sha1` package.
- **Tests:** `afcore` (settings, changes of the file, the limits in effect, the recorder - on
  Windows and Linux alike), `afweb` (a website against a database of your own, a server of
  2.1.1 on the same database included) and `affixture` with the fixtures of the account format
  in `source_dll/tests/fixtures`.

## Changes in 2.1.1

Fixes of 2.1, all in the library (`antifake_dll.dll` / `antifake_dll.so`); the script,
`settings.ini` and the database stay as they are.

- **Steam answers:** 2.1 looked for the entry of a player as `"steamid":"..."` and missed one
  written with a space after the colon, the way Steam writes its answers: the Steam country of
  the account stayed empty, and the name came from the JSON library instead (with `?` for every
  letter outside ASCII on a Linux server without a locale). White space around the colon is
  now allowed in the Steam answers and in those of ip-api.com.
- **Steam names:** with `MysqlCodepage = 1250` (the default) a Steam name was kept right but
  converted once more on its way to the console, and two Polish capitals in a row could come out
  as one `?` (W, E-ogonek, Z-dot as `W?`; G, O-acute, L-stroke as `G?`) in `/steam`, a status and
  `Get_Steam_Info`. The kept name now goes out as it is; one an older version kept as raw UTF-8
  is still converted.
- **Privacy:** with `PlayerMulti = self` or `all`, a player's `!mystatus` / `!statusa` listed every
  account of the same address, also an address more accounts share than
  `MultiAccountMaxShared` (a school, a cafe) and every address with `MultiAccountByAddress = 0`.
  The list now leaves out what `/multi` leaves out: such addresses, and a computer or Steam
  account shared by more than `MultiAccountMaxSharedComputer` accounts. The admins' list is as
  before.

## Changes in 2.1

Fixes of a full audit of the script and the library. `antifake.pas` and the library go
together (delete `antifake.psb`); an old `settings.ini` works as it is, the new key
(`MysqlServerKey`) is optional. The database file of 2.0 is read as it is.

- **`/recompile` and the end of the server** never hang or crash the server any more: a
  question to Steam or a MySQL connection still running is stopped at once, and the library
  never waits for a thread while Windows unloads it. If a thread still runs after the waits, the
  library stays loaded until the server restarts (the log says so).
- **`VisitKeepCount = 0`** means the most an account keeps (200); it used to let an account keep
  more, and the next start then lost every account, Steam answer and admin decision behind it.
  A file or journal written that way by 2.0 is read whole now.
- **Privacy:** `!mystatus` and `!statusa` show the accounts tied to the one asked about only to
  whom `PlayerMulti` lets ask `/multi` about it (by default only the admins); a player saw the
  accounts of strangers who played from the same school or cafe address. A player's status also
  no longer walks every account of the database.
- **The journal** carries a checksum per record (format 2; a 2.0 journal is still replayed); a
  record that is damaged or names an account far beyond the others ends the replay there. A
  journal that could not be written makes the stop of the script write the whole database.
  Going back to 2.0: `/storage save` first, or the changes since the last full write are lost.
- **Files:** the new file, every copy and the `.shared` file are on the disk before they take the
  place of the old one (a power cut right after a write no longer leaves a broken file); a copy
  that does not fit on the disk is not counted as made; `/storage restore` takes only a copy that
  `/storage backups` lists and nothing writes over it while it runs.
- **Engine = mysql:** one exchange sends 200 accounts at most (the rest go in the next ones),
  so the other servers no longer wait on a long one; the `.shared` file is written whole by one
  writer at a time.
- **MySQL:** `MysqlServerKey` (the server's RSA public key) keeps the password from somebody
  on the way; limits on the key and on the size of an answer. The mirror keeps two visits of one
  account from the same second as two rows.
- **Letters of places and Steam names:** on a Linux server without a locale every letter
  outside plain ASCII of a place or a Steam name became `?` (`Poland, ?wilcza`), and on Windows
  it lost its accent. The answers are now read byte for byte, and with `MysqlCodepage = 1250`
  (the default) the Polish letters are kept in the code page the game console draws for Polish
  players. A place an older version kept with a `?` is looked up again once per start, at the
  next join from its address. `[Diagnostics] Trace = 1` also writes every lookup of a place.
- **Geo:** an answer over 16 KB is refused, one lookup ends after twice `TimeoutMs`, a pause
  ip-api.com asks for is 5 minutes at most, and control characters of an answer (seen in the
  public "joined from" line) become spaces. Control characters of names are written as `?` in
  `logs/antifake`.
- **Commands:** a second command typed in the same tick (a bind with a command of ZitroStats
  and one of AntiFake) is no longer lost; `!` commands work in the team chat as well;
  `AdminCommands = 0` no longer turns off the server console and the remote admin;
  `<command>i <position>` finds an account without Steam by its computer (ZitroStats 5.7) and
  says so when it found one by the name only.
- **Settings:** `LinesPerTick` 1-10 (it allowed 30, and many lines to one player in one tick can
  stop the server), `SteamTimeoutSeconds` 2-30.
- **Linux:** `build.sh` no longer copies over the library of a running server (that crashed it):
  the new one is renamed in and used from the next start or `/recompile`; `PIC=1 sh build.sh` for
  systems with SELinux.
