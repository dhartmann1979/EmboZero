// Einstellungen auf dem T-Embed, die das Studio bearbeitet: Theme (über die Theme-App mit Argumenten),
// gespeicherte WLAN-Netze (/ext/wifi) und den FRN-Codeplug (/ext/apps_data/frn/codeplug.n8cp).

import 'dart:convert';

import 'device.dart';

// ── Theme ──────────────────────────────────────────────────────────────

class ThemeProfile {
  final String name, about;
  final int field, ink; // RGB
  const ThemeProfile(this.name, this.about, this.field, this.ink);
}

/// Wie theme_profiles.h / ui_profile_value[] in der Firmware (Eintrag 0 = Classic).
const themeProfiles = [
  ThemeProfile('Classic', 'Schwarz auf klassischem Orange', 0xFF8C00, 0x000000),
  ThemeProfile('T-Embed', 'Bernstein auf Schwarz', 0x0B0704, 0xFF8A1F),
  ThemeProfile('N8 Night', 'Nachthimmel, Eisblau (Standard)', 0x070B17, 0x5AC8FA),
  ThemeProfile('Ocean', 'Tiefsee, Cyan', 0x04121C, 0x22D3EE),
  ThemeProfile('Aurora', 'Nordlicht, Mint', 0x04130E, 0x34D399),
  ThemeProfile('Ember', 'Glut, Orange', 0x140906, 0xFB923C),
  ThemeProfile('Violet', 'Mitternacht, Lavendel', 0x0D0918, 0xC084FC),
  ThemeProfile('Graphite', 'Dunkler Stahl, Silber', 0x0B0C0F, 0xA3B1C6),
  ThemeProfile('Daylight', 'Helles Papier, Marine', 0xEEF3F9, 0x152235),
  ThemeProfile('Terminal', 'Phosphorgrün auf Schwarz', 0x0A0A0A, 0x33FF66),
  ThemeProfile('Retro LCD', 'Handheld-Grün', 0x9BBC0F, 0x0F380F),
  ThemeProfile('Contrast', 'Weiß auf Schwarz', 0x000000, 0xFFFFFF),
];

/// FuriHalDisplayScaleMode-Werte mit Namen (Reihenfolge wie im Theme-Menü).
const themeScales = [(3, 'HD'), (0, 'Smooth'), (1, 'Sharp 2x'), (2, 'Classic')];

/// LED-Farben wie im Menü Sound & Display → LED Color (notification_settings_app.c).
const ledColors = [
  (0x000000, 'Aus'),
  (0xFF0000, 'Rot'),
  (0x00FF00, 'Grün'),
  (0x0000FF, 'Blau'),
  (0x00FFFF, 'Cyan'),
  (0xFF1DCE, 'Magenta'),
  (0xFFFF00, 'Gelb'),
  (0xFFFFFF, 'Weiß'),
  (0xFFA500, 'Orange'),
  (0x8F00FF, 'Lila'),
];

/// LedEffect der Firmware (notification_app.h), Reihenfolge = Wert.
const ledEffects = ['Dauerlicht', 'Aus', 'Atmen', 'Lauflicht', 'Regenbogen', 'Blitzen', 'Scanner', 'Funkeln', 'Wischen'];

class DeviceTheme {
  int profile; // -1 = eigene Farbe / Palette
  int? custom; // RGB der eigenen Feldfarbe
  int scale;
  bool nativeMenus, hdStatusBar, hd;
  /// LED-Ring ums Drehrad (Firmware ab 2.9.0 meldet und nimmt ihn an; null = unbekannt).
  int? ledColor;
  int ledBrightness, ledEffect, ledCount;
  DeviceTheme({
    this.profile = 2,
    this.custom,
    this.scale = 3,
    this.nativeMenus = true,
    this.hdStatusBar = true,
    this.hd = true,
    this.ledColor,
    this.ledBrightness = 50,
    this.ledEffect = 0,
    this.ledCount = 8,
  });

  bool get hasLed => ledColor != null && ledCount > 0;

  /// Farbe, die der Ring gerade zeigt (null = dunkel).
  int? get ledShown => !hasLed || ledEffect == 1 || ledColor == 0 ? null : ledColor;

  /// Aus der Eigenschaft „theme“ (Firmware ab 2.8.0).
  factory DeviceTheme.fromProperty(Map<String, String> p) {
    int i(String k, int d) => int.tryParse(p[k] ?? '') ?? d;
    final field = i('color.field', 1), ink = i('color.ink', 0);
    final base = i('color.profile_base', 32), customIndex = i('color.custom_index', 11);
    var profile = -1;
    if (field == 1 && ink == 0) {
      profile = 0;
    } else if (field >= base && field < base + 2 * (themeProfiles.length - 1) && (field - base).isEven && ink == field + 1) {
      profile = 1 + (field - base) ~/ 2;
    }
    final custom = int.tryParse(p['color.custom'] ?? '', radix: 16);
    return DeviceTheme(
      profile: profile,
      custom: field == customIndex ? custom : null,
      scale: i('display.scale', 3),
      nativeMenus: p['display.menus'] != '0',
      hdStatusBar: p['display.statusbar'] != '0',
      hd: p['display.hd'] != '0',
      ledColor: int.tryParse(p['led.color'] ?? '', radix: 16),
      ledBrightness: i('led.brightness', 50),
      ledEffect: i('led.effect', 0),
      ledCount: i('led.count', 8),
    );
  }

  /// Argumente für die Theme-App („studio …“).
  String get args {
    final b = StringBuffer('studio');
    if (custom != null) {
      b.write(' custom=${custom!.toRadixString(16).padLeft(6, '0').toUpperCase()}');
    } else if (profile >= 0) {
      b.write(' profile=$profile');
    }
    if (hd) b.write(' scale=$scale menus=${nativeMenus ? 1 : 0} statusbar=${hdStatusBar ? 1 : 0}');
    if (hasLed) {
      b.write(' led=${ledColor!.toRadixString(16).padLeft(6, '0').toUpperCase()} ledbright=$ledBrightness ledeffect=$ledEffect');
    }
    return b.toString();
  }
}

extension ThemeOnDevice on Device {
  Future<DeviceTheme> readTheme() async => DeviceTheme.fromProperty(await property('theme'));
  Future<void> applyTheme(DeviceTheme t) => appStart('Theme', t.args);

  /// Fortschritt einer längeren Übertragung auf dem LED-Ring (0–100, null = läuft, -1 = fertig).
  /// Ab Embo Zero 2.9.0; ältere Firmware kennt „embo.*“ nicht, Fehler werden ignoriert.
  Future<void> ledProgress(int? percent) async {
    final v = percent == null ? 'busy' : (percent < 0 ? 'end' : '${percent.clamp(0, 100)}');
    try {
      await property('embo.progress.$v');
    } catch (_) {}
  }
}

// ── WLAN ───────────────────────────────────────────────────────────────

const wifiDir = '/ext/wifi';
const wifiConnectNext = '$wifiDir/.connect';

/// Dateiname wie wlan_passwords.c (verbotene Zeichen → _, höchstens 33 Zeichen).
String wifiFileName(String ssid) {
  final safe = ssid.replaceAll(RegExp(r'[/\\:*?"<>|]'), '_');
  return '${safe.length > 33 ? safe.substring(0, 33) : safe}.txt';
}

class WifiNetwork {
  final String ssid; // aus dem Dateinamen
  final String file;
  const WifiNetwork(this.ssid, this.file);
}

extension WifiOnDevice on Device {
  Future<List<WifiNetwork>> wifiNetworks() async {
    if (await stat(wifiDir) == null) return [];
    final out = <WifiNetwork>[];
    for (final e in await list(wifiDir)) {
      if (e.isDir || e.name.startsWith('.') || !e.name.toLowerCase().endsWith('.txt')) continue;
      out.add(WifiNetwork(e.name.substring(0, e.name.length - 4), e.name));
    }
    return out;
  }

  Future<String> wifiPassword(WifiNetwork n) async => utf8.decode(await read('$wifiDir/${n.file}'), allowMalformed: true).trim();

  Future<void> saveWifi(String ssid, String password) async {
    await makedirs(wifiDir);
    await write('$wifiDir/${wifiFileName(ssid)}', utf8.encode(password));
  }

  Future<void> deleteWifi(WifiNetwork n) => delete('$wifiDir/${n.file}');

  /// Beim nächsten WLAN-Start mit diesem Netz verbinden (Firmware ab 2.8.0).
  Future<void> connectWifiNext(String ssid) async {
    await makedirs(wifiDir);
    await write(wifiConnectNext, utf8.encode(ssid));
  }

  Future<String?> pendingWifi() async {
    if (await stat(wifiConnectNext) == null) return null;
    return utf8.decode(await read(wifiConnectNext), allowMalformed: true).trim();
  }
}

// ── FRN-Codeplug ──────────────────────────────────────────────────────

const frnCodeplug = '/ext/apps_data/frn/codeplug.n8cp';

/// Codeplug-JSON des N8-Clients. Unbekannte Schlüssel bleiben beim Schreiben erhalten.
class FrnCodeplug {
  final Map<String, dynamic> json;
  FrnCodeplug(this.json);

  /// Standardwerte der FRN-App (ohne Datei auf der SD).
  factory FrnCodeplug.empty() => FrnCodeplug({
    'n8codeplug': 1,
    'device': <String, dynamic>{},
    'homeApp': false,
    'settings': <String, dynamic>{
      'account': <String, dynamic>{
        'callsign': '',
        'opName': '',
        'email': '',
        'city': '',
        'country': 'Germany',
        'band': 'PC Only',
        'description': 'Embo Zero FRN',
      },
      'servers': <dynamic>[
        <String, dynamic>{
          'name': 'Auf der NachtSchicht',
          'host': 'frn.auf-der-nachtschicht.de',
          'port': 10024,
          'backupHost': 'frn-backup.auf-der-nachtschicht.de',
          'backupPort': 10024,
          'room': '',
        },
      ],
      'serverIndex': 0,
      'channels': <dynamic>[],
      'homeChannel': 0,
      'emboChannel': -1,
      'autoConnect': false,
      'useBackup': true,
      'status': 0,
      'rxVolume': 0.7,
      'txGainDb': 0,
      'agc': true,
      'grantBeep': true,
      'rogerBeep': false,
      'txTimeoutSec': 180,
      'deviceAlias': '',
      'cpsWlan': true,
      'emboCpsPassword': false,
    },
    'password': '',
  });

  factory FrnCodeplug.parse(String text) {
    final j = jsonDecode(text);
    if (j is! Map<String, dynamic> || j['n8codeplug'] == null) {
      throw const FormatException('Keine N8-Codeplug-Datei');
    }
    return FrnCodeplug(j);
  }

  Map<String, dynamic> get settings => (json['settings'] ??= <String, dynamic>{}) as Map<String, dynamic>;
  Map<String, dynamic> get account => (settings['account'] ??= <String, dynamic>{}) as Map<String, dynamic>;
  List<dynamic> get servers => (settings['servers'] ??= <dynamic>[]) as List<dynamic>;
  List<dynamic> get channels => (settings['channels'] ??= <dynamic>[]) as List<dynamic>;

  String get password => '${json['password'] ?? ''}';
  set password(String v) => json['password'] = v;

  String encode() => const JsonEncoder.withIndent('  ').convert(json);
}

extension FrnOnDevice on Device {
  Future<FrnCodeplug?> readFrn() async {
    if (await stat(frnCodeplug) == null) return null;
    return FrnCodeplug.parse(utf8.decode(await read(frnCodeplug)));
  }

  Future<void> writeFrn(FrnCodeplug cp) async {
    await makedirs('/ext/apps_data/frn');
    await write(frnCodeplug, utf8.encode(cp.encode()));
  }
}
