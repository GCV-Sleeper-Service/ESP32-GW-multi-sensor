#!/usr/bin/env python3
"""Supplied tests of R16b (#300, #270): the manifest validator of scripts/sensor_manifest_lib.py.

Fixed text: copy it unchanged. Run: python3 -m unittest discover -s tests/scripts -p 'test_*.py' -v
"""
from __future__ import annotations

import itertools
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import sensor_manifest_lib as lib  # noqa: E402
from sensor_manifest_lib import ManifestError, canonicalize_sensors, validate_aggregator_config  # noqa: E402

FORBIDDEN = 'a quote, an apostrophe, a backslash or a control character'


def ble(name, sid, n):
    return {'id': sid, 'name': name, 'mac': f'AA:BB:CC:DD:EE:{n:02X}', 'adapter': 'thermopro_ble'}


def ping(sid='wan_ping', name='WAN Latency', target='8.8.8.8'):
    return {'id': sid, 'name': name, 'adapter': 'icmp_ping', 'source': {'target': target}}


def system(sid='nas01', name='NAS Health'):
    return {'id': sid, 'name': name, 'adapter': 'external_push'}


def satellite(sid='sat-c3-189', name='First satellite', url='http://192.168.120.189'):
    return {'id': sid, 'name': name, 'base_url': url, 'poll_interval_seconds': 30}


def aggregator(*satellites):
    return {'schema_version': 1, 'role': 'aggregator', 'satellites': list(satellites)}


class Refused(unittest.TestCase):
    def refused(self, call, message):
        with self.assertRaises(ManifestError) as caught:
            call()
        self.assertEqual(str(caught.exception), message)


class OrderTests(Refused):
    """A3 (#300): BLE sensors first; the generator numbers them by their place in a BLE-only list."""

    def test_of_the_six_orders_only_ble_first_passes(self):
        devices = {'B': ble('Office', 'office', 1), 'P': ping(), 'S': system()}
        for order in itertools.permutations('BPS'):
            with self.subTest(order=''.join(order)):
                sensors = [devices[k] for k in order]
                if order[0] == 'B':
                    self.assertEqual([s['id'] for s in canonicalize_sensors(sensors)],
                                     [devices[k]['id'] for k in order])
                else:
                    first = devices[order[0]]['name']
                    self.refused(lambda: canonicalize_sensors(sensors),
                                 f'Sensor "Office" is a BLE sensor listed after the device "{first}"; '
                                 'list every thermopro_ble sensor first.')

    def test_a_ble_sensor_between_two_others_is_refused(self):
        sensors = [ble('Office', 'office', 1), ping(), ble('Outside', 'outside', 2), system()]
        self.refused(lambda: canonicalize_sensors(sensors),
                     'Sensor "Outside" is a BLE sensor listed after the device "WAN Latency"; '
                     'list every thermopro_ble sensor first.')

    def test_a_ble_sensor_without_an_adapter_after_a_ping_device_is_refused(self):
        """A missing adapter is thermopro_ble."""
        sensors = [ping(), {'id': 'office', 'name': 'Office', 'mac': 'AA:BB:CC:DD:EE:01'}]
        self.refused(lambda: canonicalize_sensors(sensors),
                     'Sensor "Office" is a BLE sensor listed after the device "WAN Latency"; '
                     'list every thermopro_ble sensor first.')

    def test_ping_and_system_order_between_themselves_is_free(self):
        for tail in ([ping(), system()], [system(), ping()]):
            with self.subTest(tail=[s['id'] for s in tail]):
                self.assertEqual(len(canonicalize_sensors([ble('Office', 'office', 1), *tail])), 3)

    def test_a_manifest_without_ble_sensors_passes(self):
        self.assertEqual(len(canonicalize_sensors([ping(), system()])), 2)
        self.assertEqual(len(canonicalize_sensors([system(), ping()])), 2)


class PingTests(Refused):
    """A5 (#300): one icmp_ping device per board; multi-probe is a feature after v1.0."""

    def test_a_second_icmp_ping_device_is_refused(self):
        sensors = [ble('Office', 'office', 1), ping(), ping('lan_ping', 'LAN Latency', '192.168.120.1')]
        self.refused(lambda: canonicalize_sensors(sensors),
                     'Ping device "LAN Latency" is a second icmp_ping device; the firmware probes only one.')

    def test_one_icmp_ping_device_passes(self):
        self.assertEqual(len(canonicalize_sensors([ping()])), 1)


class ExportPrefixTests(Refused):
    """C4 (#300): ids with one export prefix of the wide CSV would merge."""

    def test_two_ids_with_one_export_prefix_are_refused(self):
        for first, second in (('wan_ping', 'wan__ping'), ('nas01', 'nas01_'), ('nas01', '_nas01')):
            with self.subTest(ids=(first, second)):
                sensors = [ping(first, 'WAN Latency'), system(second, 'NAS Health')]
                self.refused(lambda: canonicalize_sensors(sensors),
                             f'Sensor id "{second}" has the export prefix "{lib.export_prefix(second)}" '
                             f'of sensor id "{first}".')

    def test_the_export_prefix_is_the_scripts_and_the_dashboards_slug(self):
        for sid, prefix in (('wan__ping', 'wan_ping'), ('_nas01_', 'nas01'), ('first_floor', 'first_floor')):
            self.assertEqual(lib.export_prefix(sid), prefix)

    def test_distinct_prefixes_pass(self):
        self.assertEqual(len(canonicalize_sensors([ping('wan_ping'), system('wan_ping2')])), 2)


class TextTests(Refused):
    """C5 (#300): names, ping targets and satellite fields are written raw into C, YAML and JS literals."""

    BAD = ('"', "'", '\\', '\x01', '\t', '\x1f', '\x7f')

    def test_sensor_names_with_a_forbidden_character_are_refused(self):
        for ch in self.BAD:
            with self.subTest(ch=repr(ch)):
                sensors = [system('nas01', f'NAS{ch}Health')]
                self.refused(lambda: canonicalize_sensors(sensors), f'Sensor "nas01" name contains {FORBIDDEN}.')
        sensors = [ble('Bob"s Room', 'bob_s_room', 1)]
        self.refused(lambda: canonicalize_sensors(sensors), f'Sensor "bob_s_room" name contains {FORBIDDEN}.')

    def test_sensor_names_with_a_line_separator_or_markup_are_refused(self):
        """#322: </script> ends the dashboard's script block, ${...} is an ESPHome substitution, U+0085 a YAML line break."""
        for ch in '\x80\x85\x9f\u2028\u2029':
            with self.subTest(ch=repr(ch)):
                self.refused(lambda: canonicalize_sensors([system('nas01', f'NAS{ch}Health')]),
                             f'Sensor "nas01" name contains {FORBIDDEN}.')
        for name in ('NAS</script>', '${1+1}', '$office'):
            with self.subTest(name=name):
                self.refused(lambda: canonicalize_sensors([system('nas01', name)]),
                             'Sensor "nas01" name contains "<" or "$".')
        self.assertEqual(canonicalize_sensors([system('nas01', 'Büro > 20 °C')])[0]['name'], 'Büro > 20 °C')

    def test_a_push_description_is_bounded_and_without_a_forbidden_character(self):
        def described(text):
            return [{**system(), 'source': {'description': text}}]
        self.assertEqual(canonicalize_sensors(described(f' {"d" * 120} '))[0]['source'], {'description': 'd' * 120})
        for text in ('d' * 121, 'a"b', "a'b", 'a\\b', 'a\nb'):
            with self.subTest(text=text[:5]):
                self.refused(lambda: canonicalize_sensors(described(text)), 'Sensor "NAS Health" source.description must be '
                             f'at most 120 characters without {FORBIDDEN}.')

    def test_a_friendly_name_that_breaks_the_generated_files_is_refused(self):
        config = {'board': 'esp32-c3-supermini', 'esphome_name': 'gw-1', 'wifi_address': '192.168.120.189'}
        lib.validate_gateway_config(config)
        lib.validate_gateway_config({**config, 'friendly_name': 'Gateway (attic) No. 1'})
        for name in (*(f'Gate{ch}way' for ch in (*self.BAD, '\x85', '\u2028', '<', '$')), 5, None):
            with self.subTest(name=repr(name)):
                self.refused(lambda: lib.validate_gateway_config({**config, 'friendly_name': name}), 'friendly_name must be a '
                             'string without a quote, an apostrophe, a backslash, a control character, "<" or "$".')

    def test_no_text_closes_the_raw_string_of_the_manifest_header(self):
        """The fields that a validator passes: a name, a ping target, a push description and the gateway's friendly_name."""
        import render_sensor_config as render
        end = ')MANIFEST'
        push = {**system('nas02', 'NAS'), 'source': {'description': f'x{end}{end}1{end}2'}}
        for sensors, gateway in (([system('nas01', f'NAS{end}')], 'Main'), ([ping(target=end)], 'Main'), ([push], 'Main'),
                                 ([system()], f'Main{end}'), ([system()], 'Main')):
            with self.subTest(sensors=sensors, gateway=gateway):
                sensors = canonicalize_sensors(sensors)
                meta = {'id': 'gw', 'name': gateway, 'role': 'satellite', 'hardware': 'ESP32-C3'}
                literal = render.generate_gateway_manifest_h(sensors, '1.0.0', gateway_meta=meta).split('[] = R"', 1)[1]
                delimiter, rest = literal.split('(', 1)
                self.assertLessEqual(len(delimiter), 16)        # the C++ limit
                body, closed, tail = rest.partition(f'){delimiter}"')
                self.assertEqual((closed, tail), (f'){delimiter}"', ';\n'))
                self.assertEqual(json.loads(body)['gateway']['name'], gateway)
                if gateway == 'Main' and end not in body:
                    self.assertEqual(delimiter, 'MANIFEST')     # the generated file of a plain config does not change

    def test_a_missing_sensor_name_is_refused(self):
        self.refused(lambda: canonicalize_sensors([{'id': 'nas01', 'adapter': 'external_push'}]),
                     'Sensor #1 is missing name.')

    def test_ping_targets_with_a_forbidden_character_or_not_a_string_are_refused(self):
        for target in ('8.8.8.8"', "8.8.8.8'", '8.8.8.8\\', '8.8.8.8\n', 'dns.google\x00', 8):
            with self.subTest(target=repr(target)):
                sensors = [ping(target=target)]
                self.refused(lambda: canonicalize_sensors(sensors),
                             f'Ping device "WAN Latency" source.target must be a string without {FORBIDDEN}.')

    def test_plain_names_and_targets_pass(self):
        sensors = [ble('First Floor', 'first_floor', 1), ping(target='dns.google'), system('nas01', 'NAS-01 (cron)')]
        self.assertEqual(len(canonicalize_sensors(sensors)), 3)

    def test_satellite_names_and_urls_with_a_forbidden_character_are_refused(self):
        for ch in self.BAD:
            with self.subTest(field='name', ch=repr(ch)):
                config = aggregator(satellite(name=f'First{ch}satellite'))
                self.refused(lambda: validate_aggregator_config(config),
                             f'Satellite "sat-c3-189" name contains {FORBIDDEN}.')
            with self.subTest(field='base_url', ch=repr(ch)):
                config = aggregator(satellite(url=f'http://192.168.120.189/a{ch}b'))
                self.refused(lambda: validate_aggregator_config(config),
                             f'Satellite "sat-c3-189" base_url contains {FORBIDDEN}.')

    def test_satellite_fields_ending_in_a_newline_are_refused(self):
        """render_sensor_config.py writes the raw id, name and base_url into C string literals."""
        for field, value, message in (
                ('id', 'sat-c3-189\n', f'Satellite #1 id contains {FORBIDDEN}.'),
                ('name', 'First satellite\n', f'Satellite "sat-c3-189" name contains {FORBIDDEN}.'),
                ('base_url', 'http://192.168.120.189\n', f'Satellite "sat-c3-189" base_url contains {FORBIDDEN}.')):
            with self.subTest(field=field):
                sat = satellite()
                sat[field] = value
                self.refused(lambda: validate_aggregator_config(aggregator(sat)), message)

    def test_a_missing_or_empty_satellite_name_is_refused(self):
        for name in (None, '', '   ', 5):
            with self.subTest(name=repr(name)):
                sat = satellite()
                if name is None:
                    del sat['name']
                else:
                    sat['name'] = name
                self.refused(lambda: validate_aggregator_config(aggregator(sat)),
                             'Satellite "sat-c3-189" is missing name.')


class LimitTests(Refused):
    """A6 and C5 (#300): the aggregator keeps id_buf[32], name_buf[64] and url_buf[128] (aggregator-runtime.h)."""

    def test_a_satellite_id_of_32_characters_is_refused_and_31_passes(self):
        ok = 's' * 30 + '1'
        self.assertEqual(validate_aggregator_config(aggregator(satellite(sid=ok)))['satellites'][0]['id'], ok)
        long_id = 'sat-' + 'x' * 28
        self.refused(lambda: validate_aggregator_config(aggregator(satellite(sid=long_id))),
                     f'Satellite id "{long_id}" is too long (32 > 31 characters).')

    def test_nine_satellites_are_refused_and_eight_pass(self):
        def config(count):
            return aggregator(*(satellite(f'sat-{i}', f'Satellite {i}', f'http://192.168.120.{i}') for i in range(1, count + 1)))
        self.assertEqual(len(validate_aggregator_config(config(8))['satellites']), 8)
        self.refused(lambda: validate_aggregator_config(config(9)), 'Aggregator config supports max 8 satellites.')

    def test_a_padded_satellite_id_and_url_come_back_stripped(self):
        sat = validate_aggregator_config(aggregator(satellite(' sat-1 ', url=' http://host/ ')))['satellites'][0]
        self.assertEqual((sat['id'], sat['base_url']), ('sat-1', 'http://host'))

    def test_a_satellite_name_over_63_bytes_is_refused(self):
        validate_aggregator_config(aggregator(satellite(name='n' * 63)))
        self.refused(lambda: validate_aggregator_config(aggregator(satellite(name='n' * 64))),
                     'Satellite "sat-c3-189" name is too long (64 > 63 bytes).')
        self.refused(lambda: validate_aggregator_config(aggregator(satellite(name='ü' * 32))),
                     'Satellite "sat-c3-189" name is too long (64 > 63 bytes).')

    def test_a_base_url_over_127_bytes_is_refused(self):
        head = 'http://192.168.120.189/'
        validate_aggregator_config(aggregator(satellite(url=head + 'p' * (127 - len(head)))))
        self.refused(lambda: validate_aggregator_config(aggregator(satellite(url=head + 'p' * (128 - len(head))))),
                     'Satellite "sat-c3-189" base_url is too long (128 > 127 bytes).')


class SaveManifestTests(unittest.TestCase):
    """#270: save_manifest() writes what load_manifest() reads back, and nothing on a refusal."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.path = Path(self.tmp.name) / 'sensors.json'

    def tearDown(self):
        self.tmp.cleanup()

    def test_save_then_load_gives_the_canonical_list(self):
        sensors = [ble('Office', 'office', 1), ping(), system()]
        lib.save_manifest(self.path, sensors)
        self.assertEqual(lib.load_manifest(self.path), canonicalize_sensors(sensors))
        self.assertEqual(json.loads(self.path.read_text(encoding='utf-8'))['schema_version'], 2)

    def test_a_refused_list_writes_nothing(self):
        self.path.write_text('{"keep": true}\n', encoding='utf-8')
        with self.assertRaises(ManifestError):
            lib.save_manifest(self.path, [ping(), ble('Office', 'office', 1)])
        self.assertEqual(self.path.read_text(encoding='utf-8'), '{"keep": true}\n')


class CheckedInManifestTests(unittest.TestCase):
    """Every checked-in manifest and aggregator config still passes the validator."""

    def test_config_manifests_and_aggregator_configs_pass(self):
        manifests = aggregators = 0
        for path in sorted((ROOT / 'config').glob('*.json')):
            payload = json.loads(path.read_text(encoding='utf-8'))
            with self.subTest(path=path.name):
                if isinstance(payload, dict) and payload.get('role') == 'aggregator':
                    validate_aggregator_config(payload)
                    aggregators += 1
                elif isinstance(payload, list) or (isinstance(payload, dict) and 'sensors' in payload):
                    lib.load_manifest(path)
                    manifests += 1
        self.assertGreaterEqual(manifests, 3)
        self.assertGreaterEqual(aggregators, 1)

    def test_fixture_manifests_pass_the_rules(self):
        """The fixtures are generated output without MACs: rebuild the input entries, then validate them."""
        checked = 0
        for path in sorted((ROOT / 'tests' / 'fixtures').rglob('*.json')):
            if path.name not in ('manifest.json', 'sensors.json'):
                continue
            payload = json.loads(path.read_text(encoding='utf-8'))
            sensors = payload['sensors'] if isinstance(payload, dict) else payload
            entries = []
            for n, s in enumerate(sensors, start=1):
                entry = {'id': s['id'], 'name': s['name'], 'adapter': s.get('adapter', 'thermopro_ble')}
                if entry['adapter'] == 'thermopro_ble':
                    entry['mac'] = f'AA:BB:CC:DD:EE:{n:02X}'
                if 'target' in (s.get('source') or {}):
                    entry['source'] = {'target': s['source']['target']}
                entries.append(entry)
            with self.subTest(path=str(path.relative_to(ROOT))):
                canonicalize_sensors(entries, allow_empty=True)
                checked += 1
        self.assertGreaterEqual(checked, 16)


if __name__ == '__main__':
    unittest.main()
