---
layout: docs
title: Quest Apps for Testers
permalink: /docs/manual/vr-quest-testers/
---

This page brings an app onto the Quest of people who test with you, through a
private *release channel* of the Meta Horizon Store: you upload a build, invite
people, and they install it like any other app, without a cable and without the
app being public. Building an app and running it on your own headset is on
[VR Setup on a Mac](../vr-quest-setup/).

> **Status.** Building, signing and the packaging check were run on a Mac with
> `examples/xr-room`. Registering an app, uploading, inviting and installing
> from an invite have **not** been done yet; those steps are written from
> Meta's pages as they were on 22 December 2026 and are corrected here once
> they have been done.

## The steps, and what each one binds you to

| | Step | Asks for | Cannot be undone |
|---|---|---|---|
| 1 | [Choose the app's id and name](#1-the-apps-id-and-name) | a decision | the id, from the first upload on |
| 2 | [Make the release key](#2-the-release-key) | a password, two backups | the key, from the first upload on |
| 3 | [Register the app](#3-register-the-app) | a Meta developer account; an ID check of the organization | nothing: an app that has not passed review can be deleted |
| 4 | [Set up the upload](#4-set-up-the-upload) | Meta's upload tool, the app's id and secret, an age group | nothing |
| 5 | [Upload](#5-upload) | a build that meets the packaging requirements | each version code counts once |
| 6 | [Invite testers](#6-invite-testers) | an e-mail address or a link each | raising the limit above 200 testers |

None of Meta's pages read for this names a fee for registering, uploading or
testing; none says in so many words that it is free either. What Meta keeps is
a share of what an app in the store sells.

## 1. The app's id and name

`APP_ID` in `clay_app()` is the app's Android id, `org.clayground.<name>`
without it. Meta binds the app you register to the id of the first build you
upload, and [refuses another one][fullest] later (written in 2017; no newer page
says otherwise). Choose an id under a domain
or a name that is yours before that upload; it must be unique among all apps on
the store.

`APP_NAME` is what testers read in their library. It should be the name you
register the app under, and [must be unique][manifest] on the platform. It can
be changed.

```cmake
clay_app( my_room
    VERSION 1.0
    APP_ID com.example.myroom
    APP_NAME "My Room"
    QUEST
    ...
)
```

An app marked `DEVELOPMENT` in its `clay_app()` is refused here. That is for a
tool that must not reach anyone else, such as the one that
[shows a sandbox from your computer](../vr/#on-the-quest-itself): it runs
whatever it is sent.

## 2. The release key

Every build of an app has to be signed with [the same certificate][packaging2]
as its first one. If the key is lost, the app gets no update any more; whoever
has the key and its password can sign builds in your name. So make one, away
from every repository, and never use the development key of `quest-run`:

```bash
mkdir -p -m 700 ~/quest-keys
/opt/homebrew/opt/openjdk@21/bin/keytool -genkeypair \
    -keystore ~/quest-keys/clayground-release.keystore -storetype PKCS12 \
    -alias clayground -keyalg RSA -keysize 4096 -validity 10000
```

It asks for a password and for your name. The name is written into every build
and can be read by anyone who has the app.

**Back it up before the first upload**: the file and the password, in two
places that do not fail together, such as a password manager that stores files
and an encrypted USB stick kept elsewhere. Then read one backup again:

```bash
/opt/homebrew/opt/openjdk@21/bin/keytool -list -keystore <the backup's path>
```

Never put it into a repository, a chat or a mail. `quest-upload` refuses a key
that lies inside the repository, and never makes one itself.

## 3. Register the app

In the [Meta Horizon Developer Dashboard](https://developers.meta.com/horizon/manage/),
with the account and organization that developer mode already needed:

1. **Verify the organization**, if the dashboard asks for it. Meta
   [requires it][orgver] "before they can publish or update apps". For a person
   it takes a government-issued ID. Meta's page does not say whether a private
   channel needs it already.
2. **Create a New App**: enter the name, choose the platform *Meta Horizon
   Store*, press Create. Registering puts nothing into the store.
3. Under **Development > API**, note the **App ID**, a number that is no secret,
   and the **App Credentials**, the app secret, which is one.

## 4. Set up the upload

**Meta's upload tool**, `ovr-platform-util`, is a program of Meta's whose source
is not public, and it acts for your developer account. Download the macOS
version from [its page][util], then:

```bash
mkdir -p ~/bin && mv ~/Downloads/ovr-platform-util ~/bin/
chmod +x ~/bin/ovr-platform-util            # makes the download a program
~/bin/ovr-platform-util version             # starts it once, sends no build
```

**The settings** go into `~/.config/clayground/quest-upload.ini`, one section
per app. What several apps share can stand once under `[DEFAULT]`.

```ini
[my_room]
meta-app-id = 1234567890
age-group = TEENS_AND_ADULTS
keystore = ~/quest-keys/clayground-release.keystore
key-alias = clayground
upload-tool = ~/bin/ovr-platform-util
```

`age-group` is a statement *you* make to Meta about who the app is for, so
`quest-upload` has no default for it: `TEENS_AND_ADULTS` (13 and older),
`MIXED_AGES` or `CHILDREN`. The last two bring [further duties][age].

**The two secrets** never go into that file, which is refused if it holds one.
On a Mac they go into the Keychain; each command asks for the value, so it does
not end up in the shell's history:

```bash
security add-generic-password -U -a release-key -s clayground-quest-keystore -w
security add-generic-password -U -a my_room -s clayground-quest-app-secret -w
```

Elsewhere, or for one run, the environment variables
`QUEST_RELEASE_KEYSTORE_PASS` and `QUEST_APP_SECRET` hold them.

## 5. Upload

First without sending anything. This builds the app, signs it with the release
key, checks it and shows the upload command with the secret blanked out. It
also works before the app is registered and lists what is still missing.

```bash
tools/quest-run/quest-upload my_room --dry-run
```

Then for real, to the channel *alpha* unless `--channel` names another:

```bash
tools/quest-run/quest-upload my_room --notes "The ramp is less steep"
```

- **The version code** comes from the time of the build in UTC: year, day of the
  year, hour and minute, as in `263561530`. So it always rises, and Meta takes a
  later build. `--version-code` sets another.
- **The production channel is refused**: a build there is on its way to Meta's
  review and the public store.
- **The secret** is on the command line of Meta's tool while it uploads, as its
  page describes no other way. Programs running on your Mac could read it there
  in that time. It is left out of the log and of what the command prints.
- **Any `clay_app()` with `QUEST`** works, also one in a project of your own:
  `--source <folder>`. `--json` gives the result as one document.

| Exit code | |
|---|---|
| 0 | uploaded, or a dry run in which every check passed |
| 1 | the upload failed; Meta's words are in the log |
| 2 | a wrong call, or a setting or a tool is missing |
| 4 | the build or the signing failed |
| 6 | the app does not meet the packaging requirements; nothing was sent |
| 130 | stopped before the upload |

### The packaging requirements

Meta checks [every upload][channels], "even alpha builds". `quest-upload` checks
the finished app for the same before it sends it. For `xr_room`, built on
22 December 2026:

| Requirement | Meta's rule | `xr_room` |
|---|---|---|
| signed with APK Signature Scheme v2 | [Packaging.2][packaging2] | yes, with v1 to v3 |
| signed with a release key | [signing][signing] | yes, with a key made for the test |
| 64-bit libraries only | [Packaging.6][vrcs] | `arm64-v8a` |
| smaller than 1 GB | [Packaging.5][vrcs] | 37 MB |
| `minSdkVersion` 29 to 34, `targetSdkVersion` 34, `compileSdkVersion` not lower | [manifest][manifest] | 32, 34, 36 |
| `installLocation` auto | [manifest][manifest] | auto |
| head tracking required, version 1 | [manifest][manifest] | yes |
| a name for people, unique on the platform | [manifest][manifest] | "Clayground Room"; whether it is taken shows when you register |
| not debuggable | [manifest][manifest] | not set, which is right |
| a start activity with `MAIN` and the VR category | [manifest][manifest] | yes |
| the start activity excluded from recents | [manifest][manifest] | yes |
| supported headsets named | [manifest][manifest] | Quest 2, Pro, 3, 3S |
| a network security configuration | [Packaging.4][packaging4] | yes, no unencrypted traffic |
| no prohibited permission | [list][prohibited] | network access only |
| no feature a headset does not have | [Packaging.3][vrcs] | none |
| an OpenXR loader built from Khronos's SDK | [Packaging.4][packaging4] | Qt's, Khronos 1.1.54; read in Qt's package list, not checked by the command |

An app with a manifest of its own (`ANDROID_DIR`) has to bring these entries
itself; `cmake/clay_app/quest/` has them. The list is Meta's of December 2026,
and Meta changes it.

## 6. Invite testers

In the dashboard under **Distribution > Release Channels**:

- **By e-mail**: the number in the channel's *Users* column > Email Invite Users.
- **By link**: the channel's name > Channel Settings > *Grant access to users by
  URL*, with approval by hand or automatic. The page behind the link takes its
  picture and text from the app's metadata, which need not be submitted.

The tester accepts, and the app is in their library in the headset and under *My
Preview Apps* in the store; the page behind the link also has *Install on
headset*. A later upload reaches them as an update.

- Testers have to be [18 or older][users]. In South Korea the app needs a rating
  first.
- A channel takes 200 testers, or 2,500 once you raise the limit, which is
  "a permanent, per-app decision".
- The link stops taking new testers 90 days after the last upload to the
  channel; the next upload opens it again.
- A headset with a build from `quest-run` on it does not take the one from the
  channel, as another key signed it. Remove the app there first; its data goes
  with it.

## What Meta asks for

**A review: no, not for a private channel.** Meta's [guide to distribution][guide]
says "distribution through release channels do not require review" (20 February
2018). The [current page][channels] (1 December 2026) has the review only on the
way to production: "you can then copy your build to the Production channel and
submit it for app review". The automatic packaging check applies to every
upload, and so do Meta's [content and app policies][options].

**Developer mode for testers: by all that is written, no; not confirmed.** No
page says it in one sentence. Meta's [device setup][setup] (13 November 2026)
says "By default, a Meta Quest device only runs apps installed from the Meta
Horizon Store", and that developer mode is for apps "from outside" it, while a
build from a channel comes through the store. To be sure, install one from an
invite on a headset with developer mode off.

**A Data Use Checkup: not for an app without Meta's Platform SDK.** "Apps that
don't use these Platform SDK features [do not need a DUC][duc]" (2 December
2026). No clayground app uses it; `Clayground.Network` has nothing to do with it.

**An age group: yes, with every upload**, [also to a channel][age] (28 October
2026). `quest-upload` sends the one from your settings.

**Costs: none named**, see [above](#the-steps-and-what-each-one-binds-you-to).

[age]: https://developers.meta.com/horizon/resources/age-groups/
[channels]: https://developers.meta.com/horizon/resources/publish-release-channels/
[duc]: https://developers.meta.com/horizon/resources/publish-data-use/
[fullest]: https://developers.meta.com/horizon/blog/using-release-channels-to-their-fullest/
[guide]: https://developers.meta.com/horizon/blog/oculus-distribution-channel-guide/
[manifest]: https://developers.meta.com/horizon/resources/publish-mobile-manifest/
[options]: https://developers.meta.com/horizon/policy/distribution-options/
[orgver]: https://developers.meta.com/horizon/resources/publish-organization-verification/
[packaging2]: https://developers.meta.com/horizon/resources/vrc-quest-packaging-2/
[packaging4]: https://developers.meta.com/horizon/resources/vrc-quest-packaging-4/
[prohibited]: https://developers.meta.com/horizon/resources/permissions-prohibited/
[setup]: https://developers.meta.com/horizon/documentation/native/android/mobile-device-setup/
[signing]: https://developers.meta.com/horizon/resources/publish-mobile-app-signing/
[users]: https://developers.meta.com/horizon/resources/publish-release-channels-add-users/
[util]: https://developers.meta.com/horizon/resources/publish-reference-platform-command-line-utility/
[vrcs]: https://developers.meta.com/horizon/resources/publish-quest-req/
