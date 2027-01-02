---
type: Simulation System
title: "Mail"
description: "Player-to-player letters with an optional item attachment: the MailRules domain rules, the mail module, packets, storage and the Mail window."
tags: [mail, social]
code: ["engine-domain/include/morgana/domain/mail/MailRules.hpp", "engine-domain/src/mail/MailRules.cpp", "engine-server/include/morgana/server/MorganaWorldCoordinator.hpp", "engine-server/src/MorganaWorldCoordinator.cpp", "engine-server/src/CoordinatorAuth.cpp", "engine-server/src/CoordinatorEconomyMail.cpp"]
symbols: ["MailRules", "MailMessageDocument", "handleSendMail", "handleMailAction", "announceMailOnLogin", "SendMail", "MailAction", "MailInbox"]
generated: { by: claude-code/claude-sonnet-5-5, at: 2026-11-14T12:00:00Z }
stale_after: 2027-05-13T00:00:00Z
---

# Mail

Players write letters to any character, online or not, with an optional attached item stack. It is the `mail` [optional module](/server/optional_modules.md) (on by default), so a realm can switch it off.

**Rules** (`MailRules`, pure, `MailRulesTest`): subject 1..60 characters (required), body up to 500, at most 50 letters in one mailbox (the sender is told "mailbox is full", so mail never silently vanishes), items bound on pickup cannot be attached, and a letter with an unclaimed attachment cannot be deleted. Claiming is all or nothing: if the whole stack does not fit the bag the letter stays unchanged and the player is told to make room.

**Flow** (`MorganaWorldCoordinator`, `MailServerTest`):
- `c_mail_send` (`SendMail(recipientName, subject, body, inventorySlotIndex = -1, amount)`): the recipient is found by name (online players first, then stored characters). The attachment is removed from the sender's bag with `setPlayerState` (so a replay sees the new bag), the `MailMessageDocument` is saved to `social/mail`, and an online recipient gets a chat notice plus a fresh `s_mail_inbox`. Mailing yourself is refused.
- `c_mail` (`MailAction(action, mailId)`): `REFRESH` (send the mailbox), `READ`, `CLAIM` (attachment into the bag) and `DELETE`. A letter that belongs to someone else is treated as gone.
- On login `announceMailOnLogin` sends the mailbox and "You have N unread letters." when there is any mail.
- The coordinator marks a replay gap for mail (like guild actions), so recordings note that mail is not replayable.

**Client**: `ClientWorldState.mailbox` holds the last `s_mail_inbox`; the **Mail** entry in the Menu opens a window with the inbox (unread letters marked `*`), a Take / Delete action row for the selected letter, and a compose form with an attachment picker over the bag. The window refreshes only when the mailbox changes, so typing is never lost.

**Script mail** (2026-12-06): `world.send_mail` (`ScriptEffect.SendMail`) lets a game's Lua mail a player a letter from any sender name with an optional plain item stack. The simulation checks the text against `MailRules.textProblem` and the item id, then emits `WorldSimulationEvent.ScriptMailRequested`; the coordinator's `postScriptMail` stores it (ignoring the 50-letter cap, as market mail does) and notifies an online recipient. The recipient may be offline (a script paying someone who is away): the simulation passes the request on for any character id and `postScriptMail` drops it only when no such character exists. Before 2026-12-14 the simulation silently dropped mail to anyone not online. Dropped while `mail` is off. Test: `MailServerTest` (offline and unknown recipients).

**Not built yet**: money attachments, sending to a whole guild or party, return-to-sender after a time limit, and the player market (`MarketListingDocument` is still unused).
