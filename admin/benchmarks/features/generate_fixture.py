# SPDX-License-Identifier: LGPL-2.1-or-later
# Synthetic workload from aggregate counts only. No real namespaces, nodes,
# identity metadata, timestamps, hashes or per-record memberships.
import collections
import math
import random
import sys
import xml.etree.ElementTree as ET

GROUPS = [(2, 1, 1), (4, 1, 1), (5, 1, 1), (7, 1, 1), (9, 1, 2), (10, 1, 1), (11, 1, 3), (12, 3, 1), (12, 13, 1), (13, 1, 2), (13, 2, 3), (13, 23, 1), (14, 1, 2), (14, 2, 1), (14, 12, 1), (15, 1, 1), (16, 1, 5), (16, 2, 2), (17, 1, 4), (18, 1, 3), (19, 1, 1), (19, 2, 1), (20, 1, 3), (21, 1, 4), (22, 1, 3), (23, 1, 4), (24, 1, 4), (25, 1, 3), (26, 1, 2), (27, 1, 1), (27, 3, 1), (28, 1, 5), (28, 17, 1), (29, 1, 10), (29, 5, 1), (30, 1, 9), (30, 2, 1), (30, 3, 1), (30, 4, 1), (31, 1, 8), (31, 2, 2), (32, 1, 7), (32, 2, 1), (32, 11, 1), (33, 1, 6), (33, 2, 1), (33, 4, 1), (33, 6, 1), (33, 7, 1), (34, 1, 5), (34, 2, 2), (34, 6, 1), (35, 1, 5), (35, 2, 1), (35, 3, 1), (36, 1, 5), (37, 1, 10), (38, 1, 5), (38, 3, 1), (39, 1, 7), (40, 1, 9), (40, 2, 1), (40, 16, 1), (41, 1, 6), (41, 3, 1), (42, 1, 9), (42, 2, 1), (42, 3, 1), (43, 1, 6), (43, 4, 1), (44, 1, 9), (44, 10, 1), (45, 1, 5), (45, 2, 2), (45, 3, 1), (45, 9, 1), (46, 1, 3), (46, 3, 1), (47, 1, 3), (47, 2, 1), (48, 1, 2), (49, 1, 2), (49, 2, 1), (49, 7, 1), (50, 1, 2), (50, 2, 3), (51, 5, 1), (52, 1, 3), (52, 2, 2), (52, 3, 2), (53, 1, 4), (53, 3, 1), (53, 10, 1), (54, 1, 5), (54, 2, 1), (54, 13, 1), (55, 1, 3), (55, 2, 2), (55, 3, 1), (55, 5, 1), (56, 1, 1), (56, 2, 4), (56, 4, 1), (56, 6, 1), (57, 1, 6), (57, 2, 2), (57, 7, 1), (58, 1, 1), (58, 3, 1), (58, 5, 1), (58, 7, 1), (58, 16, 1), (59, 1, 2), (59, 2, 1), (59, 4, 1), (59, 6, 1), (60, 1, 2), (60, 2, 1), (60, 4, 1), (60, 9, 2), (60, 16, 1), (61, 1, 6), (61, 7, 1), (62, 1, 8), (62, 4, 2), (62, 162, 1), (63, 1, 4), (63, 2, 2), (63, 3, 1), (63, 5, 1), (64, 1, 6), (64, 2, 1), (64, 3, 1), (64, 4, 1), (64, 10, 1), (65, 1, 7), (65, 2, 3), (65, 3, 2), (65, 8, 1), (65, 14, 1), (65, 25, 1), (66, 1, 8), (66, 2, 5), (66, 3, 1), (67, 1, 4), (67, 2, 1), (67, 3, 3), (67, 7, 1), (67, 10, 1), (67, 13, 1), (67, 15, 1), (68, 1, 6), (68, 2, 2), (68, 3, 2), (68, 4, 4), (68, 6, 1), (68, 7, 1), (68, 15, 1), (68, 25, 1), (69, 1, 11), (69, 2, 4), (69, 3, 2), (69, 4, 1), (69, 5, 1), (69, 8, 1), (69, 9, 1), (69, 15, 3), (69, 21, 1), (69, 38, 1), (70, 1, 5), (70, 2, 4), (70, 3, 1), (70, 4, 1), (70, 6, 2), (70, 7, 1), (70, 9, 1), (70, 11, 3), (70, 12, 1), (70, 13, 1), (70, 14, 1), (70, 19, 1), (70, 64, 1), (71, 1, 1), (71, 2, 3), (71, 3, 2), (71, 4, 3), (71, 5, 1), (71, 7, 1), (71, 10, 1), (71, 11, 1), (71, 16, 1), (71, 23, 1), (72, 1, 1), (72, 3, 2), (72, 4, 2), (72, 6, 2), (72, 7, 1), (72, 9, 1), (72, 11, 1), (72, 15, 1), (73, 3, 1), (73, 4, 1), (73, 5, 1), (73, 7, 1), (73, 15, 1), (73, 16, 1), (74, 1, 2), (74, 2, 1), (74, 4, 1), (74, 8, 1), (74, 15, 1), (75, 2, 1), (75, 6, 1), (75, 10, 1), (76, 6, 1), (109, 1, 1), (110, 2, 1), (122, 1, 1)]
LENGTHS = [(2, 1), (4, 1), (8, 2), (10, 3), (11, 2), (12, 5), (13, 10), (14, 22), (15, 8), (16, 13), (17, 18), (18, 12), (19, 12), (20, 10), (21, 4), (22, 6), (23, 10), (24, 6), (25, 1), (26, 6), (27, 16), (28, 5), (29, 4), (30, 15), (31, 16), (32, 9), (33, 5), (34, 6), (35, 13), (36, 13), (37, 18), (38, 15), (39, 5), (40, 12), (41, 12), (42, 10), (43, 5), (44, 8), (45, 17), (46, 7), (47, 8), (48, 5), (49, 4), (50, 4), (51, 3), (52, 2), (53, 2), (54, 3), (55, 2), (56, 3), (57, 1), (58, 2), (60, 1), (63, 1), (65, 1)]
FREQUENCIES = [(1, 55), (2, 34), (3, 31), (4, 63), (5, 36), (6, 20), (7, 7), (8, 4), (9, 1), (10, 10), (11, 2), (12, 1), (13, 3), (15, 2), (16, 1), (17, 2), (19, 1), (21, 3), (22, 1), (24, 2), (25, 4), (26, 1), (27, 3), (28, 3), (29, 1), (30, 3), (31, 1), (35, 1), (38, 1), (39, 1), (50, 1), (55, 1), (58, 1), (63, 1), (79, 1), (100, 1), (114, 1), (134, 1), (140, 1), (152, 1), (173, 1), (174, 1), (175, 1), (179, 1), (180, 1), (184, 2), (186, 1), (191, 1), (193, 1), (208, 2), (214, 1), (216, 1), (235, 2), (238, 1), (263, 1), (351, 1), (388, 1), (410, 1), (415, 1), (440, 1), (448, 1), (522, 1), (579, 1), (646, 1), (841, 2), (881, 1), (895, 1), (930, 1), (943, 1), (998, 1), (1009, 1), (1031, 1), (1067, 1), (1092, 1), (1105, 1), (1116, 1), (1120, 1), (1133, 2), (1143, 2), (1155, 1), (1162, 3), (1164, 1), (1167, 2), (1171, 1), (1172, 4), (1175, 1), (1177, 1), (1206, 2), (1212, 1), (1224, 1), (1226, 1), (1230, 1), (1239, 1), (1244, 1), (1246, 1), (1294, 1), (1304, 1), (1324, 1), (1334, 1), (1338, 1), (1341, 1), (1344, 1), (1373, 1), (1381, 1), (1407, 1), (1408, 1), (1422, 2), (1426, 1), (1439, 1), (1459, 1), (1467, 1), (1498, 1), (1501, 1), (1502, 1), (1532, 1), (1534, 1), (1576, 1), (1604, 1), (1616, 1), (1640, 1), (1649, 1), (1683, 1), (1706, 1)]

rng = random.Random(436129)
lengths = [length for length, n in LENGTHS for _ in range(n)]
weights = [frequency for frequency, n in FREQUENCIES for _ in range(n)]
assert len(lengths) == len(weights) == 405
rng.shuffle(lengths)
# Unique artificial ASCII names of the same length distribution.
alphabet = "0123456789abcdefghijklmnopqrstuvwxyz"
def name(index, length):
    prefix = alphabet[index // 36] + alphabet[index % 36]
    return prefix + "".join(rng.choice(alphabet) for _ in range(length - 2))

names = [name(i, length) for i, length in enumerate(lengths)]
groups = [(n, copies) for n, copies, count in GROUPS for _ in range(count)]
rng.shuffle(groups)
unique = set()
data = []
for n, copies in groups:
    while True:
        # Weighted sampling without replacement, no original co-occurrences.
        selected = frozenset(sorted(range(len(names)),
            key=lambda i: -math.log(max(rng.random(), 1e-100)) / weights[i])[:n])
        if selected not in unique:
            break
    unique.add(selected)
    data.append([selected, copies])
# Ensure even the rarest synthetic namespace occurs at least once.
usage = collections.Counter(i for selected, _ in data for i in selected)
for i in range(len(names)):
    if usage[i]:
        continue
    for j, (selected, copies) in enumerate(data):
        if copies != 1:
            continue
        replaceable = sorted(k for k in selected if usage[k] > 1)
        if not replaceable:
            continue
        k = replaceable[0]
        replacement = (selected - {k}) | {i}
        if replacement in unique:
            continue
        unique.remove(selected)
        unique.add(replacement)
        data[j][0] = replacement
        usage[k] -= 1
        usage[i] += 1
        break
    else:
        raise RuntimeError("Could not add missing synthetic namespace")
assert len(unique) == 489
records = [selected for selected, copies in data for _ in range(copies)]
rng.shuffle(records)
assert len(records) == 1710 and sum(map(len, records)) == 98924
assert len(set().union(*records)) == 405
root = ET.Element("capabilities")
for selected in records:
    query = ET.SubElement(ET.SubElement(root, "info"), "query")
    for i in sorted(selected):
        ET.SubElement(query, "feature", var=names[i])
ET.ElementTree(root).write(sys.argv[1], encoding="utf-8", xml_declaration=True)
print("Synthetic records:", len(records), "occurrences:", sum(map(len, records)),
      "unique features:", len(names), "unique sets:", len(unique),
      "UTF-16 occurrence bytes:", sum(2 * lengths[i] for record in records for i in record))
