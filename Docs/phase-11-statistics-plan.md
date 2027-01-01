# Phase 11: statistics

_Later, after the six steps of `Docs/plan-of-record.md`, section 9 (PLAN-149). Nothing is built yet. This page says what the statistics will cover. It was checked against the firmware 7.7.3.3._

**What there is to count with.** A board keeps one average for each value and quarter hour, on a small store for about 60 days on average, for some sensors less than 30. The copy in the cloud keeps the same numbers for every day, without an end. Nothing else is stored. For the statistics a board gets no new sensor, no new stored value and no calculation. Only the page grows, and with it the image of every board, which has a limit in `AGENTS.md`.

**Where they are calculated.** In the browser, never on an ESP32 and never in the cloud. For the last weeks the page takes the history that it reads from the board anyway. For a longer time the operator downloads files of the copy and opens them in the same page. They stay on that computer, and no key of the copy is ever in the page. The files hold only neutral ids, so the page asks there for the private table of the ids, to show names.

| What | For which sensors |
|---|---|
| **How complete:** how many of the quarter hours of a day have a value. It stands beside every other number | all |
| Lowest, highest and average of a day, a week and a month | every number |
| This period against the one before, and from the copy also against last year | every number |
| Hours above or below a limit, such as hours of frost | every number |
| The usual course of a day: the average for each hour | every number |
| Two sensors against each other: the difference, and the hours in which it was warmer outside than inside | temperature, humidity |
| Internet: the average answer time, the quarter hours with losses, and the longest run of them | ping |
| Energy of a day, a week and a month in kWh, the lowest use at night, and the cost at a price that the reader types in | energy meter, when there is one |
| Rain of a day and a month; average and strongest wind | weather station, when there is one |
| Share of the day in which it was open or wet, and the quarter hours in which that happened | door, leak, when there is one |

The last three rows depend on the form in which such a sensor will be stored, which is not decided yet (section 9 of the plan of record).

**The page says plainly:** "highest" is the highest average of a quarter hour, not the highest moment. A missing quarter hour counts as missing, never as 0. A day is a day of local time, so it has 92 or 100 quarter hours when the clocks change.

**What they will not do.** No forecast, no learning on a board, no new stored value, no program in the cloud. No alert comes from a statistic: alerts look at live values. They are no bill.
