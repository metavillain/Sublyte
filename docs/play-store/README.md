# Google Play: what is ready, and the owner's steps

Sublyte is **not on Google Play yet**. The owner asked for everything to be
prepared for it, but not put there now (`rules.md` § Phones and tablets). This
page is what is ready and the steps only the owner can take, in order.

Google changes these rules. They were checked on 7 December 2026 against
Google's own help pages:
[testing for new personal accounts](https://support.google.com/googleplay/android-developer/answer/14151465)
and [target API level](https://support.google.com/googleplay/android-developer/answer/11926878);
the foreground service form on 8 December 2026 against
[foreground service requirements](https://support.google.com/googleplay/android-developer/answer/13392821)
and [its newer page](https://support.google.com/googleplay/android-developer/answer/16965181).

## What is ready

| What Play needs | Where it is |
| --- | --- |
| The app bundle | Every CI run builds `Sublyte-X.Y.Z-GooglePlay.aab` beside the APK; a release puts both on its release page |
| App id | `com.sublyte.sublyte`. Play never lets it change |
| Version code | Follows the version: 0.3.0 is 300, 1.2.3 is 10203 (`tools/make-android-project.py`). Play wants it higher every upload, so every upload is a new version |
| Target API | Android 16 (API 36), what Play asks of new apps from 31 August 2026. Runs on Android 7.0 (API 24) and newer, 64-bit ARM phones and x86_64 |
| 16 KB memory pages | Built with NDK r28, which aligns for them (a Play requirement for apps targeting Android 15+) |
| Permissions | Nothing anyone is asked for. Two that Android grants at install, for playing in the background (a "media playback" foreground service): `FOREGROUND_SERVICE` and `FOREGROUND_SERVICE_MEDIA_PLAYBACK`. CI fails the build if any other appears |
| Privacy policy | [`docs/PRIVACY.md`](../PRIVACY.md): <https://github.com/metavillain/Sublyte/blob/main/docs/PRIVACY.md> |
| Listing text | [`listing.md`](listing.md), **a draft for you to change** |
| Pictures | [`pictures/`](pictures): the 512 x 512 icon, the 1024 x 500 feature graphic, four phone screenshots (1600 x 800). Redraw them after a change to the look: `build\SublyteTestHost_artefacts\Release\SublyteTestHost.exe --store docs\play-store\pictures` |

## Your steps, once

### 1. Make the upload key (on your PC, two minutes)

Play takes an app only from someone holding its upload key. You make it, and
you type its password: Claude never sees it.

`keytool` comes with Java. Android Studio has one at
`C:\Program Files\Android\Android Studio\jbr\bin\keytool.exe`; any Java JDK has
one in its `bin` folder. In a folder that is **not** inside the Sublyte repo:

```powershell
keytool -genkeypair -v -keystore sublyte-upload.p12 -storetype PKCS12 -alias sublyte-upload -keyalg RSA -keysize 4096 -validity 10000
```

It asks for a password (twice) and a name; only Google sees the name. Keep the
file and the password in your password manager or another safe place, backed
up. Lost, Google can reset an upload key (Play Console, *App integrity*), but
it takes a few days.

### 2. Give it to GitHub, as two secrets

From the folder with the key, with the [GitHub CLI](https://cli.github.com):

```powershell
[Convert]::ToBase64String([IO.File]::ReadAllBytes("$PWD\sublyte-upload.p12")) | gh secret set ANDROID_UPLOAD_KEYSTORE_BASE64 --repo metavillain/Sublyte
```

```powershell
gh secret set ANDROID_UPLOAD_KEYSTORE_PASSWORD --repo metavillain/Sublyte
```

The second one asks for the password: type it. (Or on github.com: the repo,
*Settings*, *Secrets and variables*, *Actions*, *New repository secret*, twice.)

From then on every build is signed with it; the CI log's Android job says
*Signing with the Sublyte upload key*. Until then CI signs with a throwaway key
made for that run, which Play refuses, and a newer test APK only installs after
the older one is uninstalled. That uninstall is needed once more, the first
time a phone goes from a throwaway-signed APK to an upload-key one.

### 3. A Google Play developer account

At <https://play.google.com/console>: a one-time US$25 fee and an identity
check. A **personal** account made after November 2023 must run a **closed
test with at least 12 testers, opted in for 14 days in a row**, before the app
can go to everyone. Plan for those two weeks and those twelve people (friends'
Google accounts are fine).

### 4. Create the app

*Create app*: name **Sublyte**, default language English (United States),
*App* (not game), *Free*. A free app can never become paid.

### 5. The App content forms: Sublyte's answers

| Form | Answer |
| --- | --- |
| Privacy policy | <https://github.com/metavillain/Sublyte/blob/main/docs/PRIVACY.md> |
| App access | All functionality is available without special access |
| Ads | No, the app has no ads |
| Content rating | Answer the questionnaire: no violence, no user content, no sharing, no purchases, no gambling. Expect *Everyone* / *PEGI 3* |
| Target audience | **Your choice.** Including ages under 13 brings Google's Families policy and a longer review; Sublyte already meets it (no ads, no data) |
| Data safety | Collects or shares no user data: *No* to the first question |
| Advertising ID | No |
| Foreground service permissions | **Media playback.** Description: "Keeps the chord loop playing after you leave Sublyte, or after you press Play on its home-screen widget, with a notification that has Roll and Stop. If it stopped, the music would cut off." Play also wants **a link to a short video** of it: start the loop (from the widget or the app), go to the home screen, show it still playing with its notification. A phone screen recording, uploaded to YouTube as *Unlisted*, will do. Only you can make it |
| Government, financial, health, news apps | No |

### 6. The store listing

Copy from [`listing.md`](listing.md) (change what you like first) and upload
the pictures. Category: **Music & Audio**. Play needs a contact email, which is
shown publicly: use one you are happy to publish. Website:
<https://github.com/metavillain/Sublyte>.

### 7. The closed test, then everyone

1. *Test and release*, *Testing*, *Closed testing*: create a track.
2. Accept **Play App Signing** when asked (the default): Google keeps the key
   that signs what people download; you upload with yours.
3. Upload `Sublyte-X.Y.Z-GooglePlay.aab` from a release page made **after**
   step 2 (it must be signed with your upload key).
4. Add the testers (an email list, or a Google Group), choose countries, and
   send them the opt-in link. They install it from Play and keep it 14 days.
5. Then the Dashboard offers *Apply for production*: a few questions about the
   test. After Google's review the app can go to everyone.

## Every release after that

Release as usual (bump the version, tag; CI builds the bundle), then upload the
new `.aab` to the track and paste the release notes. The APK on the download
page is signed with your upload key and Play's copies with Google's, so a phone
cannot move between the two without uninstalling first. Android allows no other
way for an app installed from two places.
