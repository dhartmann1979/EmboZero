// Einstellungen (shared_preferences).

import 'package:shared_preferences/shared_preferences.dart';

import '../firmware/releases.dart';

class AppSettings {
  late SharedPreferences _p;

  String source = defaultRepo;
  bool prerelease = true;
  bool autoconnect = true;
  bool wake = true;
  bool autostream = true;
  bool autoCatalog = true;
  String manualPort = '';
  String preset = 'n8'; // N8 Night (N8schicht-Design, seit 2.6)
  String font = 'plex';
  double scale = 1.0;
  bool effects = true;
  // Automatische Updates
  bool appUpdates = true; // nach neuer Studio-Version sehen
  bool firmwareNotice = true; // beim Verbinden auf neue Firmware hinweisen
  bool autoSync = true; // SD-Karte inkl. Apps beim Verbinden auf den Stand des Releases bringen
  String skippedAppVersion = '';
  // WLAN/Bluetooth: Schlüssel gekoppelter T-Embeds (Host → Schlüssel) und zuletzt genutztes Funk-Ziel
  Map<String, String> wifiKeys = {};
  String lastWireless = '';

  Future<void> load() async {
    _p = await SharedPreferences.getInstance();
    source = _p.getString('source') ?? source;
    prerelease = _p.getBool('prerelease') ?? prerelease;
    autoconnect = _p.getBool('autoconnect') ?? autoconnect;
    wake = _p.getBool('wake') ?? wake;
    autostream = _p.getBool('autostream') ?? autostream;
    autoCatalog = _p.getBool('autoCatalog') ?? autoCatalog;
    manualPort = _p.getString('manualPort') ?? manualPort;
    preset = _p.getString('preset') ?? preset;
    // Einmalig auf das N8schicht-Design umstellen (2.6): das alte Standardprofil „T-Embed“ wird zu „N8 Night“.
    if (!(_p.getBool('n8look') ?? false)) {
      if (preset == 'tembed') preset = 'n8';
      await _p.setBool('n8look', true);
      await _p.setString('preset', preset);
    }
    font = _p.getString('font') ?? font;
    scale = _p.getDouble('scale') ?? scale;
    effects = _p.getBool('effects') ?? effects;
    appUpdates = _p.getBool('appUpdates') ?? appUpdates;
    firmwareNotice = _p.getBool('firmwareNotice') ?? firmwareNotice;
    autoSync = _p.getBool('autoSync') ?? autoSync;
    skippedAppVersion = _p.getString('skippedAppVersion') ?? skippedAppVersion;
    wifiKeys = {
      for (final e in _p.getStringList('wifiKeys') ?? const <String>[])
        if (e.contains('=')) e.substring(0, e.lastIndexOf('=')): e.substring(e.lastIndexOf('=') + 1),
    };
    lastWireless = _p.getString('lastWireless') ?? lastWireless;
  }

  Future<void> save() async {
    await _p.setString('source', source);
    await _p.setBool('prerelease', prerelease);
    await _p.setBool('autoconnect', autoconnect);
    await _p.setBool('wake', wake);
    await _p.setBool('autostream', autostream);
    await _p.setBool('autoCatalog', autoCatalog);
    await _p.setString('manualPort', manualPort);
    await _p.setString('preset', preset);
    await _p.setString('font', font);
    await _p.setDouble('scale', scale);
    await _p.setBool('effects', effects);
    await _p.setBool('appUpdates', appUpdates);
    await _p.setBool('firmwareNotice', firmwareNotice);
    await _p.setBool('autoSync', autoSync);
    await _p.setString('skippedAppVersion', skippedAppVersion);
    await _p.setStringList('wifiKeys', [for (final e in wifiKeys.entries) '${e.key}=${e.value}']);
    await _p.setString('lastWireless', lastWireless);
  }
}
