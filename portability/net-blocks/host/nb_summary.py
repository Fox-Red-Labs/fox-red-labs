#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Count what each console log of the network blocks image shows. Usage: nb_summary.py <log folder>
A line can be lost when the demo's own prints share the UART, so a count of 0 for one run is read with the others."""
import glob, re, sys

CHECKS = [
    ('dns_ok', r'NB: dns name=\S+ ok'), ('dns_invalid_fails', r'NB: dns name=no-such-name.invalid fail'),
    ('sntp_ok_of_5', r'NB: sntp ok'), ('sntp_closed_port_timeout', r'NB: sntp closed_port err=-100'),
    ('clock_set', r'NB: sntp clock_settime rc=0'), ('get_time_20', r'NB: http get_time ok=20/20'),
    ('empty_200', r'NB: http empty status=200 len=0'), ('404', r'NB: http notfound status=404'),
    ('truncated_-4', r'NB: http truncated status=-4'), ('chunked_refused', r'NB: http chunked status=-3'),
    ('stall_timeout', r'NB: http stall status=-2'), ('closed_port_-1', r'NB: http refused status=-1'),
    ('bytes_sizes_complete_of_5', r'NB: http bytes want=(\d+) got=\1 status=200'),
    ('tls_good_200', r'NB: tls good status=200 verify=0x0'), ('tls_64k_200', r'NB: tls bytes got=65536 status=200'),
    ('tls_wrong_host_refused', r'NB: tls wrong_hostname status=-5 verify=0x4'),
    ('tls_untrusted_ca_refused', r'NB: tls untrusted_ca status=-5 verify=0x8'),
    ('tls_plain_port_refused', r'NB: tls plain_port status=-5'), ('mdns_started', r'NB: mdns name='),
    ('server_listening', r'NB: server listening'), ('done', r'NB: done'),
]
for f in sorted(glob.glob(sys.argv[1] + '/run*-console.log')):
    t = open(f).read()
    up = re.search(r'^\s*([\d.]+) STATUS:: IPv4: UP', t, re.M)
    sta = re.search(r'^\s*([\d.]+) \[WLAN EVENT\] STA Connected', t, re.M)
    gt = re.search(r'NB: http get_time ok=(\d+)/20 median_ms=(\d+) max_ms=(\d+)', t)
    mb = re.search(r'want=1048576 got=(\d+) status=200 ms=(\d+) kbit_s=(\d+)', t)
    tg = re.search(r'NB: tls good status=200 verify=0x0 total_ms=(\d+)', t)
    tb = re.search(r'NB: tls bytes got=65536 status=200 ms=(\d+)', t)
    rtt = [int(x) for x in re.findall(r'NB: sntp ok unix_ms=\d+ rtt_ms=(\d+)', t)]
    print(f.split('/')[-1], 'assoc_s=%s ipv4_up_s=%s' % (sta.group(1) if sta else '-', up.group(1) if up else '-'))
    print('  counts:', ' '.join('%s=%d' % (n, len(re.findall(p, t))) for n, p in CHECKS))
    print('  get_time:', gt.groups() if gt else '-', ' 1MiB:', mb.groups() if mb else '-', ' tls good ms:', tg.group(1) if tg else '-',
          ' tls 64k ms:', tb.group(1) if tb else '-', ' sntp rtt:', rtt)
