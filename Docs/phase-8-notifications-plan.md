# Phase 8: honest values, then alerts

_Steps 2, 3 and 4 of `Docs/plan-of-record.md`, section 9. The five rules there bind them through their tasks._

An alert is only as good as the value behind it. So the aggregator first learns to tell the truth about its satellites (step 2), then a missing value shows as missing (step 3), and only then a message goes out (step 4).

## Step 2: the aggregator tells the truth

**What is built**
- **The satellites.** The pause of five minutes holds for a satellite that is away. A failed side request is not a lost satellite. A cut or too long answer is an error.
- **The store.** `CONFIG_NVS_ALLOCATE_CACHE_IN_SPIRAM` keeps the index of the history store in the external memory. Without it the store of .191 no longer opens once it holds about 700 to 900 windows, because each takes about 44 bytes of the internal memory (calculated, seen on no board). At four new windows a day 700 are reached at the end of May 2027: **step 2 is on .191 before that.**
- **The name service.** From this step on each new image holds `espressif/mdns` 1.11.3; the satellites get theirs with step 3. It repairs a known fault (mDNS, CVE-2026-64860). ESPHome stays at 2026.4.1 (PLAN-146).
- **What a board says of itself.** `/api/status/full` names the commit of the image, the lowest free internal memory since the start (`min_free_internal`), and the time that the start needed for the history store. From then on the commit tells the old image of a board from the new one, for the board script too. This step still raises `VERSION`, because the old image of .191 names no commit; after it only the closure does (`Docs/development-routine.md`, section 7). So the guard lines of `AGENTS.md` that tell two images apart by the version change before the task of this step is written: they then name the commit, or the version where an image names none (section 9, "Order").
- **The tools.** The test of old and new firmware (section 9, rule 2) takes any two commits, the sensors and the store size of a board, and a full store. The three old scripts `scripts/device-test-v7.6.0.*.sh` go: one adds satellites, one deletes some and resets the whole list, and all three run on .191 by default. `scripts/stress-test-httpd-stack.sh`, which `AGENTS.md` asks for, loses its default address, .189, refuses a protected board, and asks for the history of a sensor that the board has (#318). By this step at the latest `scripts/change_sensor_number.py` and a comment in `firmware/core/data-model.h` no longer tell the operator to delete the whole history after a change of the sensors: that advice is from the time of the old store. **Until then nobody runs the three, the fourth only with the address of a test board, and nobody follows that advice.**

**Left as it is:** the stored bytes; the list of satellites, with everything that reads, adds or deletes one; the page.

**It is done when**
- with .173 off the pause holds, the count of failures does not fall back to 0, and .184 stays "reachable". A failed side request does not mark a satellite as lost. A cut or too long answer never reaches the page as a good one. A poll task that does not start is an error in the log;
- .192 is cleared (its history is deleted, its satellites and settings stay) and gets the export of .191 with made-up older windows, in a file under the name of .192, with the date and the word "made-up" in it. With about 500 windows the image that .191 runs today and the new one serve the same points. With about 1,500, which is one year, the start needs less than 2.5 seconds for the store. After five power cuts during an import, 24 saves and a restart every point is served. Then .192 is cleared again;
- each of the four builds holds `espressif/mdns` 1.11.3 and no older one. No packet that restarts a board is written or sent;
- no satellite image holds the new code of the aggregator;
- on .191 the list of satellites is the same as before.

**What a way back does not undo.** From about 700 to 900 stored windows on (calculated), the old image cannot open the history of .191. The points stay in flash, but new ones are not stored until an image with the setting runs again. So from 700 windows on the operator decides anew before this old image goes back.

## Step 3: honest values

**What is built.** A point is stored only when the clock is set. After a crash or a loss of power it counts as not set until the time server has answered. A planned restart changes nothing: a set clock stays set, and one that is not set stays so. The board saves before each planned restart: at an upload, at the button of the page, and after 15 minutes without Wi-Fi. A value whose source stopped turns to "no data" after one empty quarter hour. The live answer of a board says for each value when it came, and each card shows how old its value is. The page loads files of other companies: two chart libraries, its fonts and the photo of a sensor. It no longer waits for any of them: without the Internet it opens at once, and only the curves, the fonts and the photo are missing. The libraries come into a page that can delete history, so they get an `integrity` attribute. The live values go on during an import, and the text on the page says so. Each button that deletes stored history first asks for the name of the board, typed by hand.

**Left as it is:** the form and the time stamp of a stored point, the hourly save, the import, and the delete itself: only its question changes.

**The price, accepted:** after a crash while the Internet is away, a board stores no point until the time server answers. That is why its last task is high.

**It is done when**
- host tests set the clock hours after the first samples: the first stored point holds only samples from after that, and the live value shows all the time. A start after a crash counts the clock as not set. On .184 the Internet is blocked and the power is cut: no point is stored until the time server has answered, and none has a false time;
- **.184 is the proof board for .189:** no step before gives it new firmware, and it is not cleared before the run that counts: when the store of .189 is short of free entries, `AGENTS.md` wants that of .184 short of them too. Both numbers are read, not assumed. In this run it also shows the way back once. Its image has about 39 KB left to the 90 % that `AGENTS.md` allows. Over that it gets no new firmware, and then .189 gets none either;
- then, with room in its store: the old image goes back after minute 15. Later, with the new image on the board again, the button is pressed in minute 55. Each time the new image saves first, and no finished point is lost. On .173 and .184 two hours without Wi-Fi lose none;
- **the save never blocks a restart.** It waits at most two seconds for the lock. A held lock, a failed save or a restart task that does not start still ends in a restart, and the log says why. A host test restarts during a delete, an import and a key count: no deleted point comes back;
- **the save before a restart erases no stored window.** If the point of minute 15 has no room, it is left out, and the log says so. A host test shows it on a full store, before and after minute 15, also in the hour that opens a new window;
- one value is sent to a test satellite through `/api/ingest`. After an empty quarter hour the board, its card and the page of .192 show a dash. The battery is real, because an alert can need it (a ThermoPro TP357 tells only 0, 50 or 100 %); the signal is real or absent. A ping that could not run is never stored as 0 % (PLAN-117), and a ping task that does not start is logged;
- browser tests show: a silent sensor looks old, also after a reload; an older answer never replaces a newer one; a gateway that goes and comes back is shown right; during an import the live values go on, and after it one timer runs, not two; a satellite with the id `settings` or `all` opens its own view; a changed chart library does not run, and the page says in plain words that the charts are missing; no delete is sent before the name of the board was typed; while the servers of these files stay silent, the page opens all the same;
- the text `Current Time` has one format. .191 has run the image for a day before .189 gets it.

**What a way back does not undo:** the points that were stored, or not stored, while the step ran.

## Step 4: alerts

**What is built.** The aggregator compares each new reading with the operator's rules. While a rule is met, it sends a message, and sends it again at an interval. When the trouble is over, a last message says so, and the alert is reset. In this step a message is the only action. Common monitoring systems work the same way, and this step follows their practice (PLAN-145). A rule has four parts:

```text
IF      the conditions are met          a value for so many readings in a row, or a silence
AND     the time fits                   hours of the day, minutes of the hour, days of the week or of the month
THEN    send a message, and again       to one or several channels, at an interval
UNTIL   the trouble is over             for so many minutes, or until the time ends
```

```json
{"settings": {"repeat": 240, "calm": 10},
 "rules": [
  {"name": "Frost", "sensor": "sat-1/garden", "when": [{"value": "temp", "below": 0, "readings": 5}], "repeat": 0, "to": ["telegram", "ntfy"]},
  {"name": "Study too warm", "sensor": "sat-1/study", "when": [{"value": "temp", "above": 26, "readings": 4}], "minutes": "0-30", "repeat": 5},
  {"name": "Damp and cold", "sensor": ["sat-1/cellar", "sat-1/bath"], "when": [{"value": "hum", "above": 75}, {"value": "temp", "below": 12}]},
  {"name": "Leak", "sensor": "sat-1/washing", "when": [{"value": "wet", "is": true}], "repeat": 5, "to": ["telegram"]},
  {"name": "Storm", "sensor": "sat-1/weather", "when": [{"value": "gust", "above": 60}], "hours": "07:00-12:00", "weekdays": "mon-fri"},
  {"name": "Close the windows", "sensor": "sat-1/garden", "when": [{"value": "temp", "above": "sat-1/study"}]},
  {"name": "Garden is silent", "sensor": "sat-1/garden", "when": [{"silent": 45}]},
  {"name": "I am alive", "sensor": "agg-1/wan_ping", "when": [{"value": "success_pct", "above": -1}], "hours": "09:00-10:00", "repeat": 0}
]}
```

These rules are examples, not the rules of a real house. The first rule reads: when the temperature in the garden drops below 0 and the next 4 readings are below 0 too, send one message over two channels, and another when the frost is over. The second: when the study is above 26 in 4 readings in a row, and it is one of the first 30 minutes of an hour, send a message, and again every 5 minutes. At minute 30 it falls silent; if the study is still too warm at the next full hour, it rings again. The third: as long as the cellar is damp and cold at the same time, send a message every 4 hours; the bath has an alert of its own. The fourth: as long as there is water, send a message every 5 minutes. The last one is always met, so it sends one message each morning. That is a sign of life: when none comes, something on the way is broken.

| In a rule | What it says | Without it |
|---|---|---|
| `name` | the first words of the message, at most 40 bytes. Each name stands only once | – |
| `sensor` | the gateway and its sensor, or a list of them. Each sensor of a list has an alert of its own | – |
| `when` | one to four conditions. All of them must be met at the same time. An "or" is a second rule | – |
| `hours`, `minutes`, `weekdays`, `days` | when the rule may ring, in local time. From 7 until noon: `07:00-12:00`, over midnight: `22:00-06:30`, until midnight: `18:00-24:00`. The first half of every hour: `0-30`, the second: `30-60`, over the full hour: `50-10`. Monday to Friday: `mon-fri`. The days 1 to 7 and 15 of each month: `1-7,15`. All that are given must fit. `hours` and `minutes` together must leave at least ten minutes in a row, or the rule is refused. `hours` and `minutes` take one span; a second one is a second rule | always |
| `repeat` | the minutes until the message is sent again, as long as the rule is met: with 15 it comes every quarter of an hour. 0: it is sent once, or once in each time of the rule | as in the settings |
| `calm` | the minutes without trouble after which the alert is over. 0: the first good reading ends it | as in the settings |
| `to` | the channels that get the message | as in the settings |
| `off` | `true`: the rule is switched off | it is on |

| In a condition | What it says | For |
|---|---|---|
| `value` | which value, by its name in the answer of the board, such as `temp`, `hum`, `batt`, `ping_ms` or `success_pct` | all but `silent` |
| `below`, `above` | a number; a value exactly on it does not meet the condition. Or another sensor: `"above": "sat-1/study"` means higher than the same value in the study | numbers |
| `is` | `true` (any number but 0), `false` (0), a number, or a text: exactly this | on and off, numbers, texts |
| `starts`, `has` | the text begins with this, or contains it. Here and in `is` capital letters do not matter | texts |
| `silent` | so many minutes without any new reading. No other condition may stand beside it | a sensor that fell silent |
| `readings` | how many readings in a row must meet the condition. Without it the first one is enough | all but `silent` |
| `sensor` | another sensor than the one of the rule | all |

| In the settings, for all rules | At the start | What it says |
|---|---|---|
| `repeat`, `calm` | 240 and 10 | as above, for each rule that names no number of its own |
| `to` | all channels | the same |
| `away` | 15 | a satellite needs no rule: after so many minutes without an answer a message goes out. 0: never. Then nobody hears that it is away, and the alerts of its sensors pause all the same |
| `no_reading` | 1440 | the same for each value that a rule needs: after so many minutes without a new reading a message goes out, one for all rules. 0: never |

The messages about a satellite and about a value are alerts like any other: they are sent again, and they end after the `calm` of the settings. For a satellite each answer is a good reading, and three looks in a row without one are trouble again. They come at any hour. **Each number that makes an alert begin, repeat or end stands in a rule or in the settings.** Fixed are the brakes, such as one message a minute, and the three looks after which a satellite counts as away.

**The life of an alert**
- **A reading is a new value.** Every 30 seconds .191 asks each satellite for its values, and every five minutes while the satellite is away. A value counts only once: if the sensor has not spoken since the last look, nothing is counted. So `readings` is a count and not a time: 5 readings take two minutes or more. What comes and goes between two looks is not seen. "No data" is no reading. A reading that meets its condition is a bad one, any other is a good one.
- **It begins** when all conditions of its rule are met at the same time, and the time fits. Each condition counts its own readings, and they need not come at the same moment. A good reading sets the count back to zero.
- **It goes on** as long as the last reading of every condition is a bad one. The message goes out again every `repeat` minutes.
- **It is over** when `calm` minutes have passed without trouble. The board counts them from the first good reading of any condition, and then waits for one more good reading before it says so; with `calm` 0 the first good one is enough. While the last reading is a good one, no message is sent. When the last reading of every condition is a bad one again before that, it is the same alert, and its messages go on, whatever `readings` says; trouble that comes later is a new one. The last message says that it is over, with both times. For a rule with `silent` the `calm` is never shorter than its own minutes, unless the rule names one.
- **It also ends** when its rule is switched off or removed, or when its sensor is taken out of the rule. When only a channel is taken out, it ends in that channel. The last message then says this, and not that the trouble is over. A new name ends nothing.
- **What is not known begins nothing and ends nothing.** A value is not known while it shows "no data", while the other sensor that is its limit has none, or while its satellite is away, which means that it gave no answer to three looks in a row. So a sensor that dies never ends an alert: the messages go on until the operator mutes it. If its last reading was a good one, they stay away until a bad one comes or the board restarts; the message of `no_reading` tells of the sensor. Only while its satellite is away do they pause, because the message about the satellite, which comes after the minutes of `away`, then stands for all its sensors. A silence is different: its minutes count on while the sensor shows "no data". They begin anew with each new reading, at a start of the aggregator, and when the rule is new or changed. While the satellite is away they stand still; a short gap does not start them anew.
- **The time is one more condition.** The readings are counted all day, also when the time does not fit. So a rule rings as soon as its time begins, if its trouble is there by then. When its time ends, an open alert is closed without a message: this silence does not mean that the trouble is over. When the time comes back and the trouble is still there, it rings anew, whatever its `repeat` says. A value that shows "no data" by then does not ring anew; the message of `no_reading` tells of it. A rule with `silent` does ring anew. Only if the board had no power or no clock from one of its times into the next does an alert count on as the same one, and it rings anew one time later. After midnight the new day counts: one o'clock on Saturday morning is Saturday. Without a clock such a rule waits: it begins nothing, repeats nothing and ends nothing. All other minutes, such as those of `repeat`, `calm` and `silent`, are counted by the running time of the board, so a clock that is set anew changes none of them.
- **A new sensor needs no new code here.** A rule finds its value by its name in the answer of the board, also for a kind of sensor that comes later. A sensor that speaks only when something changes, such as a door contact, needs a gateway that holds a short signal for a minute and sends the last value again each minute, but only while the sensor itself gives a sign of life; after that the value shows "no data". Today every sensor gives only numbers. Texts come with the work on any sensor of ESPHome (section 9); until then only tests use `starts` and `has`.

**The rules live on the aggregator itself.** Its page has a tab "Alerts". There the operator sees, adds, changes, switches off and removes rules, all with the login. No Internet, no repository, no second board and no new firmware is needed.
- A rule is typed as text, like the lines above. The board checks it at once and says in plain words what is wrong; then the old rule stays. A good one goes into the flash first and then into use. The page shows it as a sentence, with the last reading of each value. The settings are checked in the same way.
- A rule for a gateway or a value that the board does not show at the moment is saved all the same. The answer says so, with the names that it does show.
- **The page saves all rules and settings as one file, and loads such a file.** That is the backup, and the way onto another aggregator. Its name holds the name of the aggregator, the day and the time. Loading takes each rule by itself: one with the same name is replaced, no other goes, and the page names each one that it refused. So it can be done again at any time. The file can tell when nobody is at home, so it stays private.

**One or several channels.** A channel is an address that takes a message. Telegram and ntfy come first; a further service needs its address and the form of its text. Each channel stands for itself: when one fails, the others go on. No text waits anywhere: the board remembers when each alert began and ended and which channel knows of it, and each try writes the message anew from that. So after a pause one message comes, with a line for each alert that is open and for each that came and went meanwhile; repeats that were missed are not sent later, and neither is an alert whose time is over. The public server of ntfy takes 250 messages a day from one home, and a repeat every 5 minutes makes 288: there take 15 minutes or more, or a server in the house. The page sends a test message to each channel. Without a channel it still shows each alert.

**The begin and the end of each alert are logged** when they happen, also while no channel works. Each line names its channel, and it stands there as "not sent" until that channel has taken the message. A repeat is not logged, and neither is the closing of an alert by its time. So what comes and goes while no channel works, or begins at the very end of its time, is at least in the log. The aggregator keeps the last 50 lines: the time, the rule, its sensor, the value of each condition and the channel. The message on the phone says the same, and names its aggregator. The log lies in flash, and so does a note for each open alert, from its begin until its end was told or its time closed it: after a power cut it does not ring as a new one. One that no channel had taken yet is still told, with the time at which it began, unless its time is over by then; an end that had not gone out is told too; and one that was muted stays muted. After each start all counts and minutes begin anew.

**Against a flood, as monitoring systems do it**

| Accepted practice | Its name elsewhere | Here |
|---|---|---|
| Wait before an alert begins | `for`, pending period | `readings` |
| Do not end it at the first good value | `keep_firing_for`, recovery period | `calm` |
| Say it again, but not at each reading | `repeat_interval` | `repeat` |
| Put together what comes together | grouping | One message names everything that is new or due in its channel, and also the other open alerts that are repeated there. After it all of them wait their full time again, so they do not ring one after the other. A channel gets at most one message a minute, of at most 4,000 bytes. What is new comes first, and what has no room follows a minute later |
| Let the cause silence what follows from it | inhibition, dependency | While a satellite is away, its alert stands for all its sensors |
| Acknowledge | acknowledge, silence | An alert can be muted on the page as long as its trouble lasts, also between the times of its rule. Then every channel is silent about it until the trouble is over, or until the operator takes the mute back |
| Ring only at certain times | active time intervals | `hours`, `minutes`, `weekdays`, `days` |

**A home without the Internet.** The rules, the page, the log and the alerts work there too. Two things must then come from the home network: a channel, such as an ntfy server on a machine in the house, and the time, for example from a router that answers in place of the time servers on the Internet, because without a clock no point is stored. An Android phone rings at once, an iPhone perhaps hours later, because the quick way to it leads over Apple's servers on the Internet (read in the pages of ntfy). A time server of the home as a setting comes with the work after step 6 (section 9).

**Neither a token nor the address of a channel stands in git,** nor do they pass through the page, which speaks plain http. The token is the password of the sender at Telegram. At the public server of ntfy the address itself is the password: whoever knows it can read the alerts and send false ones. Both stand in `firmware/secrets.yaml` and nowhere else, for each aggregator under names of its own. A channel without them sends nothing, and the page says "off" beside it; all else goes on. A message holds the names of the rule and of its sensor, and the vendor can read them. Each aggregator has a sender of its own, and .192 sends into a chat of its own, so a trial never looks like an alarm. **An image that holds a token or a key is a secret too, and so is its build folder:** it stays on the build host, where git does not see it, and never goes into a pull request, an artifact, a log or a chat. An upload sends it through the home network without encryption, as today with the Wi-Fi password in it: `esphome upload` of 2026.4.1 does not encrypt it (read in its source).

**How it is built.** Our own code is small: one function checks a rule, and one takes a reading and says whether an alert begins, goes on or is over. Both are tested without a board. The rest are ready parts: `http_request` of ESPHome for the message, the key-value store of ESP-IDF for rules and log. All of it runs on the main loop, the only place that may call `http_request`. Only the main loop reads and writes this store. A request of the page only leaves a checked rule in memory, under a lock, and is answered at once; the main loop writes it, and the page shows "saved" when it is written, or why it is not. `CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC` puts the memory of the encrypted connection into the external memory, from the first image on.

**The place is the partition `coredump`:** 64 KB in every partition table of this repository, which nothing uses, because ESPHome leaves the part that writes core dumps out of its images; a check in the code, new with this step, stops the build of an image that would write one there. Thus rules, settings and log share no room with the history, the list of satellites or the Wi-Fi data, and the partition table stays as it is. The store is started by the pointer to this partition (`nvs_flash_init_partition_ptr()`), because a start by its name finds only partitions of the subtype `nvs`. That works with the code of ESP-IDF 5.5.4 on a computer; on a board it is not tried yet. **The new code never erases a partition:** if this store does not start, the alerts stay off. The page says so, and so does one message. There is room for 24 rules of at most 512 bytes each. .191 has this partition, by its own answer to `GET /api/storage-stats`.

**The first task holds only the connection,** on .192 alone: one fixed message. What does a dead address do to the board? It is tried with a name that does not resolve, a name server that stays silent, an address that does not answer, one that takes the request and stays silent, a wrong token and a refusal.

**What an alert must never do**
- **Restart a board or delay the hourly save.** `http_request` has `timeout: 5s` and `watchdog_timeout: 60s` from the first image on: the first does not bound the search for the name, which takes 7 seconds for each name server that stays silent (calculated from the source). A try holds the main loop. So none starts in the minute before a quarter hour or before the save of minute 10, two channels never try in the same look, and after a failed try a channel rests for five minutes. Only if a dead address still restarts the board or delays the save does the sending get a small task of its own.
- **Keep a board in a loop of restarts.** Rules and open alerts come back at each start, and so would a fault that they set off. **After three crashes within an hour, whatever their cause, the aggregator starts with the alerts switched off,** until the operator switches them on again on the page. A power cut is no crash. The page says that they are off, and one message says it too. That message is tried until a channel takes it. But the try is noted in flash before it, and after a further restart it is not tried again, so it cannot start the loop anew. Everything else goes on: the history is worth more than an alert.
- **Show the token.** ESPHome prints the whole address of a refused request, and with Telegram the token is part of it. So this log line is switched off. A test looks for the token and for the address of each channel in the log and on the page, also after a refusal.
- **Lose a rule in silence.** Each rule, the settings, each line of the log and the note for each open alert are saved by themselves, as text (`nvs_set_str`) and never as a blob. So a power cut touches only the one that is being written, and that one has its old or its new text (tried on a computer, with a cut at every write). If the connection breaks while a rule is saved, the web server can hand over the incomplete request as if it were whole (read in its source): so each request ends with a mark, and without it nothing is changed. After a return to an older image that has alerts too, a rule that it does not know stays in flash and sleeps, and the page says so. An aggregator that starts without any rule, or cannot open their store, says so in one message.
- **Stay silent about a value that never comes.** The page shows each rule with its last reading, so a mistyped name is seen at once. After `no_reading` minutes a message says it too. The time in which its satellite is away does not count.
- **Be the only protection of life or property.** No vendor promises that a message arrives. While the power of the house is away, or the aggregator is dead, no message arrives; while the Internet is away, only a channel in the house brings one. When only the sending fails, for example because the token was ended, the page says so, and the sign of life does not come. A dead aggregator shows in the alarm of the copy too, about half a day later.

**It is done when**
- each point above is shown;
- host tests show each kind of condition, the count, the repeat, the calm, hours over midnight, minutes of the hour, weekdays, days of the month and the change to summer time, a time that begins in the middle of the trouble, a clock that is not set, several conditions, a list of sensors, another sensor as the limit, a sensor that dies while its alert is open, a satellite that is away for long and for short times, and a rule for a value that no rule had before, without new code. They show two channels of which one fails, a mute and its end, a time that is over before a channel works, and a power cut while an alert is open, also one that no channel had taken yet and one whose end had not gone out;
- a host test with the code of ESP-IDF shows that the rules, the settings and the log change no byte outside the partition `coredump`, also when this store does not start because its pages are full or come from a newer version. No line of the change erases a partition (PLAN-141);
- each kind of message was seen once from .192, after the operator's go: it begins, it is repeated, it is over, and for a satellite that is away .173 is switched off. A changed limit on the page makes a rule ring, not a changed room and not a new image. Then, after a second go, .191 has sent its first messages: at each start that it has no rule yet, and real ones by a rule that stands there for that hour. So this go comes before the upload;
- after a power cut the page of .192 still shows the rules, the settings, the open alert and the log. After a power cut at each write, as a host test with the code of ESP-IDF, each other rule is there, and the changed one has its old or its new text;
- the board refuses each wrong rule with the fault in plain words, and the old one stays: an unknown word, a name that another rule has, a condition without a limit or with two, two limits that no value can pass at the same time, hours and minutes that never fit together, conditions that all name a sensor of their own, a number that is too small, more than 512 bytes. A request that is cut at any place changes nothing;
- a rule that is added, changed, renamed, switched off or removed while the board runs gives no false message, and its next trouble is told. A sensor that joins or leaves a list changes nothing for the others;
- on .192 all rules are removed, the saved file is loaded, and all rules are the same as before;
- with the Internet blocked for .192 its page opens, a rule is changed there, and a small server in the house gets its message;
- a fault that is planted into an alert restarts .192 three times; then its page opens, its history is served, and the rule can be removed;
- a test token that was ended at the vendor is refused, and the page says so;
- rule 5 holds with a message to two channels, an open page and a history read. **If the memory does not hold, the step stops and the operator decides.**

**What a way back does not undo:** a message that was sent; the rules and the log, which an older image leaves alone; the token in the flash of the board, which the operator ends at the vendor.
