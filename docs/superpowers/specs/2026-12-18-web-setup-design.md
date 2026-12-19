# Setup page on the home WiFi (BMS-69)

Date: 2026-12-18 · Status: approved (mockup reviewed by the user)

## Goal

Today the settings form (add a WiFi network, MQTT broker) is served only by the `BMS-Monitor-Setup` hotspot at
192.168.4.1. When the Core2 is already on the home WiFi, the user should not have to join the hotspot: the
**Network** button opens the same form at the Core2's own address, gated by a one-time code shown on its screen,
with a QR code the phone camera can scan.

## Behaviour

- **Network button** (Settings page 2):
  - Core2 connected to WiFi → **home mode**. The page is served at `http://<ip>/`, and the screen shows the setup screen with:
    - a QR code for `http://<ip>/?code=<code>`;
    - the address;
    - the 8-digit code, grouped `4827 1903`;
    - `CLOSES IN m:ss`.
  - Not connected → **hotspot mode**, as today. The setup screen shows:
    - a QR code that joins the hotspot (`WIFI:T:WPA;S:BMS-Monitor-Setup;P:<password>;;`);
    - the network name;
    - the 8-digit password;
    - `THEN OPEN 192.168.4.1`;
    - the countdown.
  - The cold-boot fallback (no WiFi saved or none connects) opens hotspot mode as today.
- **The page** is the existing form (`core/PortalPage`): add or update a WiFi network, and the MQTT broker.
  Passwords are never sent back to the browser.
- **Unlock (home mode only):**
  - Opening `/?code=<code>` with the right code sets a session cookie and redirects to `/`.
  - Without a valid cookie, `/` shows a code page (one numeric field, POST `/unlock`). Spaces in a typed code are ignored.
  - The 5th wrong code closes the page.
  - `/save` without a valid cookie is refused (403, code page).
- **Save:**
  - The form is applied and saved as today.
  - MQTT reconnects when the page closes, 3 s after the save.
  - A WiFi change is used the next time the Core2 joins that network; home mode never reconnects WiFi.
- **Close:** after a save (3 s), after 10 minutes, with **CLOSE** (middle button), or (home mode) when WiFi drops.
  The code, the cookie token and the hotspot password exist only while open.
- **While open:**
  - the Core2 stays awake (as today for the hotspot);
  - home mode pauses battery polls until it closes;
  - hotspot mode keeps today's rule: polls pause while a phone is joined.
- **Setup screen:**
  - **Layout:** it replaces the content area between header and button bar in HUD, Neon and Classic: QR on white (with quiet zone) at the left, texts on the right, in the theme's colours.
  - **Button bar:** only `CLOSE` (middle).
  - **Buttons:** PREV and NEXT do nothing, and taps on the content do nothing.
  - **Redraw:** the countdown follows the existing once-a-second redraw.

## Security

- **Code:** 8 digits from `esp_random`, new at each opening. The 5-try limit makes guessing hopeless.
- **Session cookie:** `bms_session=<32 hex>; Path=/; HttpOnly; SameSite=Strict`.
  - The token comes from `esp_random` and is valid until the page closes.
  - Comparison is constant time.
  - SameSite=Strict stops other sites from posting the form.
- **Plain HTTP:** the home WiFi's encryption covers the air. A device on the LAN could read the traffic, which is why the page opens only on request and for at most 10 minutes.
- **Secrets on screen only:** the code, the token and the hotspot password are never printed on serial, logged, saved or committed.
- **Screenshots:** none of the setup screen is committed, not even with the placeholders.

## Units

- **`core/WebSetup.{h,cpp}`** (native-tested), namespace `bms::websetup`:
  - mode choice;
  - URL and WiFi-QR texts (escape `\ ; , : "`);
  - code grouping and countdown text;
  - session token;
  - `Gate` (code check, wrong-code count, cookie check, Set-Cookie value).
- **`core/PortalPage`:** `codePage(notice)`.
- **`core/DemoData`:** `setupView(...)` (replaces `setupBanner`) builds the screen's `SetupView` from the portal state, or from the `demo banner on|home|off` placeholders: password/code `00000000`, address `192.168.1.50`. The placeholders never show a real secret.
- **`hw/Portal`:** `startHotspot` (today's `start`) and `startHome`. Both share the form and save handlers.
  - Home mode: no soft AP, no DNS, no WiFi mode change, and a 404 for unknown paths.
  - `collectHeaders("Cookie")` is needed to read cookies.
- **`App`:**
  - Network → `startSetup()` picks the mode.
  - Console `web` opens home mode (refuses when not on WiFi); `portal` keeps opening the hotspot.
  - MODE closes the setup screen.
  - Polls pause in home mode.
  - WiFi lost closes home mode.
- **`ui`:**
  - `ThemeRenderer::drawSetupScreen` replaces `drawPortalBanner` in HUD, Neon and Classic.
  - The button bar shows only CLOSE while it is up.
  - QR via M5GFX `qrcode()`.

## Testing

- **Native unit tests:**
  - WebSetup: mode, URL, QR escaping, grouping, countdown, token format, and Gate (right code, spaces, wrong-code count to 5, cookie parsing among other cookies, wrong or empty token, after close);
  - `codePage`;
  - `setupView` and the `demo banner` parsing.
- **Device** (one flash, at the end):
  - from the Mac over the LAN, after console `web`:
    - `/` without the code gives the code page;
    - `/save` without the cookie gives 403;
    - five wrong codes close the page;
    - an unknown path gives 404;
  - the user scans the QR with the phone, sees the form, and presses CLOSE.

## Out of scope

mDNS name, HTTPS, more settings on the page, an always-on server.
