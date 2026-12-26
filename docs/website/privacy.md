---
layout: website
lang: en
title: Privacy policy
permalink: /privacy/
other: /datenschutz/
---
# Privacy policy for OpenClonk Mobile

Last updated: 26 December 2026

This policy applies to the app OpenClonk (OpenClonk Mobile) and to these web pages.

## In short

- I do not run any servers for the app and do not receive any data about you through the app.
- There are no ads, no tracking and no analytics services. You do not need an account.
- Your players, saved games and settings are stored on your device.
- Data only leaves your device when you use the network features. They are listed below.

## Controller

{% include contact.html %}

## Data on your device

The app stores on your device:

- players with their name, color, progress and the picture, if you have chosen one
- saved games, recordings, settings and downloaded mods
- the nickname, name and channel you enter in the chat, and the last password used for a network game
- your league account and a login token, if you take part in the league and save the login
- logs for finding errors. The log of network games contains player names and network addresses, but no chat messages. The general log may also contain player names and network addresses.

The logs stay on the device until you save them and pass them on yourself. You can delete them under Options > Log.

If you choose a player picture from your photos, the app only receives that one picture.

On iPhone and iPad, the data of the app may be part of the backup of your device, for example in iCloud. You can change this in the settings of the system.

## Games in the same Wi-Fi

When you open the network page, the app searches for games in the local network. When you play with others, the devices exchange directly:

- the network addresses and the nickname (without a nickname, the name of your player)
- your player with its name, color, progress and picture
- game moves and chat messages

This connection is not encrypted. Others in the same network can read chat messages and the password of a game. Do not use a password there that you also use elsewhere.

## Features that use the internet

For these features, the app connects to servers that do not belong to me. Their operators always see the IP address of your device, because no connection is possible without it. The operators decide how long they store data. I have no access to it.

### List of internet games

If the "Internet" button on the network page is on, the app loads the list of games from league.openclonk.org. It is on at first, and you can turn it off there. The IP address, the version of the app, the operating system and the chosen language are transmitted.

### Your own games on the internet

If you start a game while the "Internet" button is on, the game is published in this list. Others then see the title and state of the game, your comment, the names and colors of the players, the nicknames and the network addresses of your device. A Wi-Fi game is not published there.

The server netpuncher.openclonk.org helps devices to find each other over the internet. It receives the IP addresses of the devices involved. After that, the devices exchange the same data as in a Wi-Fi game, also without encryption.

### League

The league is off at first. If you take part in a league game, your league account, your password or a login token and the results are transmitted to league.openclonk.org.

### Mods

When you open the "Mods" page or download something there, the app connects to mods.openclonk.org. The IP address, your search terms, the chosen mods, the version of the app and the chosen language are transmitted.

### Chat

The chat only connects when you tap "Connect". It uses the public chat network euIRC (irc.euirc.net). The IP address, your nickname, the name and the password, if you enter them, and your messages are transmitted. Other people in the chat can see your nickname, the name you entered and your messages and, depending on the settings of the chat network, also your internet address. The connection is not encrypted. Only enter your real name there if you want to.

## App stores

If you get the app from an app store, its operator processes data under its own rules. It may provide me with statistics and crash reports, for example if you have agreed to this in the settings of your device. I only use them to fix errors and improve the app.

## If you write to me

I then process your contact details and the content of your message in order to answer you. I delete them when they are no longer needed for this and no law requires me to keep them.
{% if site.contact.form != "" %}
The contact form is provided by Tally BV from Belgium on my behalf. It only opens when you tap the link. Tally stores what you enter for me in the European Union. To let me know about your message, Tally may send it to me by email through a service in the USA. [Tally](https://tally.so/help/gdpr) tells you more.
{% endif %}
## These web pages

These pages are hosted on GitHub Pages, a service of GitHub, Inc. in the USA. GitHub stores the IP addresses of visitors for security reasons. The [privacy statement of GitHub](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement) tells you more. I do not use cookies or analytics services on these pages myself.

## Legal bases

- The transmissions in the app are necessary to carry out the feature you use (Art. 6(1)(b) GDPR).
- Answering requests, evaluating crash reports and providing these pages securely are based on my legitimate interest in answering questions and offering the app and the pages reliably (Art. 6(1)(f) GDPR).

## Deleting data and changing consent

- You can delete players, mods and logs in the app.
- To delete all data, including saved games and settings, uninstall the app on Android, iPhone and iPad. On SailfishOS, also delete the folder `~/.local/share/org.openclonk/openclonk` afterwards.
- On iPhone and iPad, you can change the access to the local network in the settings of the system.
- For data at league.openclonk.org, mods.openclonk.org or euIRC, please contact their operators. You can reach them through [openclonk.org](https://www.openclonk.org/) and [euirc.net](https://www.euirc.net/).

## Your rights

You have the right to access, rectification, erasure, restriction of processing and data portability. You can object to processing that is based on a legitimate interest. To do so, write to me at the address above. You can also lodge a complaint with a data protection supervisory authority.

## Changes

When the app changes, I update this policy. Earlier versions are in the [public history](https://github.com/MuggleWue/openclonk/commits/master/docs/website/privacy.md).
