# Phase 9: the copy in the cloud

_Steps 1 and 5 of `Docs/plan-of-record.md`, section 9. The five rules there bind them through their tasks. In this file a gateway is a board that keeps a history: a satellite or an aggregator. The bucket is the place of the copy in the cloud, the store is the flash of a board. The copy is "sent"; "upload" always means new firmware._

## 1. What, and why so

Once an hour the history of each protected board (`AGENTS.md`, "Device Testing"), with all its sensors, is copied into a bucket at Google Cloud (PLAN-143). Today these are two: the aggregator .191 and its satellite .189. The test boards are not copied, because they hold nothing that must be kept. A board that joins the protected boards joins the copy in the same change.

**Nothing is built for just these two.** Any aggregator, satellite or sensor can be copied, without new code. By hand it needs:
- its lines in the settings file of the sender, which give each sensor its neutral id. In step 5 these lines stand in the settings of the aggregator, on its page, so a new sensor of a satellite needs no new firmware there. A new satellite does: an image holds only as many satellites as it was built with (PLAN-050);
- a new id for the gateway whose sensors change (section 2), and one run of "all days";
- for a further gateway 62 more in the number of the alarm (section 3). Without that one silent gateway no longer rings.

In step 5 an aggregator, whichever it is, sends its own history and that of every satellite in its list. Two things wait for work that section 9 names: a second satellite in the list of .191, and a new sensor on a board whose store is full. The script can copy both before that; such a sensor makes the alarm ring sooner, because its gateway writes fewer files.

```text
 step 1:   .191 ---+
           .189 ---+--> script on the build host ----> bucket: one file for each gateway and day

 step 5:   .189 -------> .191, an aggregator --------> the same bucket, the same files
           a further satellite --^
```

- **There is no program of ours in the cloud.** The sender writes files straight into the bucket. So nothing of ours can fail there.
- **The boards stay the source.** Without the cloud they measure, store and answer as before. Sending is off by default. The copy says what the board says: a false value on the board is in the copy too. If it is repaired on the board within two weeks, the copy follows.
- **Finished days stay.** So the copy grows, while a board drops its oldest windows when its store is full. No file is deleted by age.
- **The copy is a second safety copy. But where `AGENTS.md` asks for an export or a backup, it does not count.** Its files carry a neutral id, and the newest days are written over. Before an upload, a delete or an import only an export counts: a dated file on the build host that nothing replaces.
- **The sender works with the three big clouds: Google Cloud Storage, Amazon S3 and Azure Blob Storage** (PLAN-143). Its settings say which one: the address and the region, at Azure no region. Where the key lies stands in section 4. The files are the same. The operator's copy lies at Google, and this way is proven. Amazon and Azure ran only against test servers so far; the trial there, with made-up values, comes before step 5 (section 6).
- First a script on the build host sends (step 1), later the aggregator itself (step 5). A satellite never sends. Other ways out, such as MQTT or a storage at home, get a study after step 5 (section 9 of the plan of record).

## 2. The file

One file for each gateway and UTC day, named `<gateway>/<YYYY-MM-DD>.csv`. The ids in this example are made up:

```text
device,metric,epoch,value
a7,temp,1700000100,21.50
a7,temp,1700001000,
```

- One line for each stored value: the id of the sensor, the metric, the seconds since 1970, the value as the board prints it. No value means that the board measured nothing. No line means that the board has no row.
- It is the format of `scripts/history_backup.py`, so a file can go onto a test board when the ids are changed back into names. Into .189 and .191 goes only an export of the same board (`AGENTS.md`). Should a file of the copy ever be needed there, a pull request first changes that guard.
- **Only neutral ids leave the house: one letter and a number.** The script refuses any other id, and any word behind the comma that is not the metric. No name, no room, no address, no MAC address and no login goes out. **A sensor that a board stores and the settings do not name is not sent.** The script of this repository says so in its log in each run; no e-mail comes. So the operator reads the end of that log once a month, with the board check, and after each change of a sensor or a gateway. Within one gateway an id belongs to one sensor and is never used again. **When a sensor is added to a gateway or taken from it, the gateway gets a new id, and "all days" runs once.** The files under the old id stay as they are. Without a new id the nightly run would write the last 14 days again without the old sensor. When a sensor was added, the day of the change stays without its last hour.
- The table that says which id is which sensor stays private. For step 1 it stands in the settings of the script on the build host, for step 5 in the settings of the aggregator, behind the login. It never goes into a file that git tracks, nor into a pull request or a chat. The log on the build host names the address and the sensor of a read that failed, so it stays private too.

## 3. A run

| When | Which days it writes |
|---|---|
| each hour, in minute 12 unless another is set | today and yesterday, over the files that are there |
| once a night | the last 14 days, over the files that are there |
| by hand: **"all days"** | each day that the board has and the bucket has not. **It replaces nothing** |

**The minute is a setting.** For the script it is the first number in its line of the timer on the build host; for the aggregator it stands among its settings (step 5). Any minute from 12 to 55 will do, also for the nightly run. Best are 12 to 14: then a file normally holds only what the board has already saved. At a later minute, or after a save that failed, it also holds newer values, which a crash of the board can still take back; the next run writes the file again. This minute has nothing to do with `persist_minute` in the YAML of the boards: that is minute 10, in which a board saves into its own flash.

1. The sender asks each board for its name and reads each sensor through the public history route. It needs no login and changes nothing on a board.
2. If one answer is not 200, is cut or has no row, or if a board with another name than the settings give answers, nothing is written for this gateway in this run, and the log says so.
3. The hourly and the nightly run write a finished day only if each sensor has it from its first quarter hour on. So a sensor that lost its whole history on the board cannot spoil a finished day in the copy. The day of the loss, and a day of which the board lost only some hours, are written over with less: the copy says what the board says. Their last good file can be brought back (section 4), under a second name: under its own the nightly run may write over it again for two weeks.
4. There is no list, no state and no second try. The next run is the second try, and a pause of up to twelve days heals by itself. After a longer one the operator runs the script once with the number of days since the stop, plus two, at most 364. "All days" would leave the day of the stop cut, because its file is there.

**The alarm.** The cloud counts each time a file arrives. Fewer than 90 in 24 hours, with two gateways, send the operator an e-mail (each further gateway adds 62 to this number): the copy has stopped, one gateway is missing, or one sensor has lost its history. **An alarm that closes by itself proves nothing:** a lost record on a board makes it ring for one or two days only, also when the store is full. After each alarm, and once a month, the operator runs the board check of section 9 on each protected board. **No alarm rings when a board lost only some hours of a day,** because the files still come. The board check finds that if an earlier export has those hours. Newer ones show only on the page, as a gap that the other sensors do not have. For the same reason the alarm rings only after about two weeks when a board still answers but no longer saves (tried with a made-up board). The board check sees that at once.

**The first copy** is "all days". It can be stopped and started again.

## 4. The key, and the accepted risk

- The key of a sender can write and replace files in one bucket, at Google also delete them, at Azure also lock them or move them into the archive. It cannot read or list them, and it cannot change the bucket. At Azure the key is the signed end of an address, bound to a policy of its own on the container (a "stored access policy"): there the operator moves its last day, or ends this key alone. Each sender has a key of its own, and the test boards have a bucket of their own. Only the operator's own sign-in can read the copy, and public access is closed.
- The key lies in one file on the build host, outside every checkout and readable for one user. The script of this repository gets it through its environment, as `AGENTS.md` asks of a script; the one that runs until then reads that file itself. In step 5 the key of the aggregator stands in `firmware/secrets.yaml`, and an image that holds it is a secret like one that holds a token (`Docs/phase-8-notifications-plan.md`, step 4). The key never goes into a tracked file, a pull request, a log or a chat. Whoever has full access to the build host can read it; a coding agent has none (PLAN-138).
- **What a stolen key can do.** Until the operator ends the key, a thief can do all of this with the files of the copy, and add more files. The history cannot be read with it, and no board can be reached. **Nothing stops this by itself, and nothing limits the cost by itself:** the operator only gets an e-mail when the cost passes set amounts.
- **No alarm notices changed old files.** After a theft the key is ended and a new one is made. At Azure the files that were locked or moved into the archive are freed first; the page of the script says how. Then one run of the script with 364 days writes every finished day again that all sensors of a board still hold. **A replaced or deleted file can be brought back for 60 days,** so it is still there when the monthly board check finds a loss. No cloud does that by itself: the operator sets a soft delete of 60 days at Google and at Azure, and versions with a rule of 60 days at Amazon. It counts only when the bucket shows this number and one replaced file was brought back (sections 5 and 6). Only the older days need this; if nobody sees the damage in that time, it stays.
- **The operator accepts this risk (PLAN-144).** It is the price of a design without a part of ours in the cloud. The history on the boards is not at risk. Nobody adds a service, a second project or a stop program against it without a new decision row.

## 5. Step 1 is done when

- the alarm rang before the first file was sent, and closed by itself after it;
- the operator has looked at the files in a local folder first, and each value stands at the right sensor;
- **all days of both boards are in the cloud:** downloaded or by their checksums, they equal an export of the same day. Only windows that the board dropped in between may differ;
- a second run of "all days" ends without an error and replaces nothing. One replaced file was brought back, and the bucket shows its 60 days;
- the hourly and the nightly run stand in the timer of the build host, and the cloud shows each hourly run of a full day. An empty log alone proves nothing: it is empty too when nothing runs;
- _by pull requests:_ the board check of section 9 is in this repository, and so are the script, a page and an example of its settings with made-up names, for each of the three clouds. Their tests run in CI and find each planted fault. The page and the example name the risk of a stolen key, and the page says what was tried at a real cloud and what only against a test server. Then the timer runs the script of this repository.

The operator has shown the first three points, the way back of a replaced file, and the 60 days of the bucket.

## 6. Step 5: the aggregator sends the copy itself

**Before its task is written,** the script has written, replaced and left alone a file at Amazon and at Azure, and a replaced file was brought back there, from a bucket that shows its 60 days. At each the alarm rang while no file came, and it closed by itself when enough files came. The operator opens an account at each for this; made-up values are enough.

**What is built.** One task of its own with low priority, which follows sections 2 and 3 and writes the same files as the script, to the same three clouds. It sends its own history and that of every satellite in its list, with every sensor that has an id, and reads its own the same way as theirs. File and encrypted connection use the external memory. The address of the bucket, its region and the key stand in `firmware/secrets.yaml`, for each aggregator under names of its own. The minute of the hour and the table of ids are settings of the aggregator: the operator changes them on its page, and nothing is compiled there for a new sensor. They lie beside the rules of the alerts, in the partition `coredump`, and in the same saved file. **The table of a gateway is never changed, only replaced by one under a new gateway id,** and the board refuses anything else: a wrong line would be live within the hour, and the night run would write 14 finished days under the wrong id. Without them nothing is sent, and the page says "off". The page shows for each gateway the last file that was sent, or the last error, never the key. "All days" stays with the script.

**It is done when**
- the firmware makes the same files as the script from the same answers, byte for byte. Host tests use a cut answer, an empty one, a sensor that lost its history and a wrong id. A change in the table of a gateway without a new gateway id is refused. An answer that fills the buffer is an error. A sensor or a satellite without an id is not sent, and the page names it;
- .192 writes only into test buckets, after the operator's go: one at each of the three clouds, one after the other. At each a day of its files equals that of the script;
- after 48 hours without the Internet, on .192 only, with a restart and with .173 off for some hours, the next nightly run makes the files equal again;
- a host test with the code of ESP-IDF shows that the minute and the table of ids change no byte outside the partition `coredump` and leave the rules, the settings and the log of the alerts as they were. No line of the change erases a partition (PLAN-141);
- **the hourly save is never late or missed,** also when the cloud takes a file and never answers. The task never holds the lock of the history while it sends, and it writes nothing into flash;
- an alert goes out also while a file is sent, and no satellite turns to "away" because of the sending;
- **rule 5 holds** on .192 and on .191, with an open page, a history read, a save while a file is sent, and an alert;
- a key that was ended is refused, and the page says so. Tried once with the key of .192 at each cloud. No key stands in a log or on the page, also not the address that holds it at Azure;
- on .191, after the operator's second go, script and board both send for a day, the board some minutes later, and the files equal the export. Then the script is switched off. After one more day the alarm is still closed, and the files of that day equal the export too: until then the script could hide a fault of the board.

**If the memory does not hold,** the old image goes back, the script stays the sender, and step 6 follows. That is no failure, and no third way is tried.

**What a way back does not undo:** data that has left the house, and the key in the flash of the board, which the operator ends. With an older image on .191 the script, whose key stays, is switched on again on the same day.
