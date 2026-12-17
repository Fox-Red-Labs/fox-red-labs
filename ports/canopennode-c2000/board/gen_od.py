#!/usr/bin/env python3
"""Builds board/OD.h and board/OD.c from CANopenNode's own generated example dictionary (example/OD.c, OD.h,
made by CANopenEditor from DS301_profile.xpd) by adding the application objects of this port in the generator's format.
Run:  python3 gen_od.py       (reads ../../../third-party/canopennode/example, writes OD.h and OD.c next to this file)
Changes to the upstream dictionary:
  0x1016:1  heartbeat consumer watches node 10 with a 1000 ms limit
  0x1017    heartbeat producer 250 ms
  0x1800    TPDO1 valid, event driven (COB-ID 0x180 + node id)
  0x1A00    TPDO1 maps 0x2000:0 (32 bit)
  0x2000 u32 counter (TPDO mapped), 0x2001 u8, 0x2002 u16, 0x2003 u32 read/write test values, 0x2004 u32 (RPDO1 target),
  0x2010 octet string of 200 octets
  0x1400 RPDO1 receives COB-ID 0x18A (this node's own TPDO1) and 0x1600 maps it to 0x2004:0 (32 bit): the PDO round trip
"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
src = os.path.join(here, "..", "..", "..", "third-party", "canopennode", "example")  # upstream example dictionary, unmodified
h = open(os.path.join(src, "OD.h")).read()
c = open(os.path.join(src, "OD.c")).read()

def sub1(pat, rep, s, flags=0):
    s2, n = re.subn(pat, rep, s, count=1, flags=flags)
    assert n == 1, pat
    return s2

NOTE = "\n    Application objects 0x2000 to 0x2004 and 0x2010 added by ports/canopennode-c2000/board/gen_od.py\n"
h = sub1(r"(    DON'T EDIT THIS FILE MANUALLY !!!!\n)", r"\1" + NOTE.replace("\\", "\\\\"), h)
c = sub1(r"(    DON'T EDIT THIS FILE MANUALLY, UNLESS YOU KNOW WHAT YOU ARE DOING !!!!\n)", r"\1" + NOTE.replace("\\", "\\\\"), c)

# OD.h: data members, shortcuts
h = sub1(r"(        uint32_t COB_IDServerToClientTx;\n    \} x1200_SDOServerParameter;\n)",
         r"\1    uint32_t x2000_counter;\n    uint8_t x2001_testU8;\n    uint16_t x2002_testU16;\n    uint32_t x2003_testU32;\n    uint32_t x2004_rpdoTarget;\n    uint8_t x2010_blob[200];\n", h)
h = sub1(r"(#define OD_ENTRY_H1A03 &OD->list\[32\]\n)",
         r"\1#define OD_ENTRY_H2000 &OD->list[33]\n#define OD_ENTRY_H2001 &OD->list[34]\n#define OD_ENTRY_H2002 &OD->list[35]\n#define OD_ENTRY_H2003 &OD->list[36]\n#define OD_ENTRY_H2004 &OD->list[37]\n#define OD_ENTRY_H2010 &OD->list[38]\n", h)
h = sub1(r"(#define OD_ENTRY_H1A03_TPDOMappingParameter &OD->list\[32\]\n)",
         r"\1#define OD_ENTRY_H2000_counter &OD->list[33]\n#define OD_ENTRY_H2001_testU8 &OD->list[34]\n#define OD_ENTRY_H2002_testU16 &OD->list[35]\n#define OD_ENTRY_H2003_testU32 &OD->list[36]\n#define OD_ENTRY_H2004_rpdoTarget &OD->list[37]\n#define OD_ENTRY_H2010_blob &OD->list[38]\n", h)

# OD.c: initial values
c = sub1(r"(\.x1016_consumerHeartbeatTime = \{)0x00000000", r"\g<1>0x000A03E8", c)
c = sub1(r"\.x1017_producerHeartbeatTime = 0x0000", ".x1017_producerHeartbeatTime = 0x00FA", c)
c = sub1(r"(\.x1800_TPDOCommunicationParameter = \{\n        \.highestSub_indexSupported = 0x06,\n        \.COB_IDUsedByTPDO = )0xC0000180", r"\g<1>0x40000180", c)
c = sub1(r"(\.x1A00_TPDOMappingParameter = \{\n        \.numberOfMappedApplicationObjectsInPDO = )0x00,\n        \.applicationObject1 = 0x00000000",
         r"\g<1>0x01,\n        .applicationObject1 = 0x20000020", c)
c = sub1(r"(        \.COB_IDServerToClientTx = 0x00000580\n    \})\n\};",
         r"\1,\n    .x2000_counter = 0,\n    .x2001_testU8 = 0,\n    .x2002_testU16 = 0,\n    .x2003_testU32 = 0,\n    .x2004_rpdoTarget = 0,\n    .x2010_blob = {0}\n};", c)
c = sub1(r"(\.x1400_RPDOCommunicationParameter = \{\n        \.highestSub_indexSupported = 0x05,\n        \.COB_IDUsedByRPDO = )0x80000200", r"\g<1>0x0000018A", c)
c = sub1(r"(\.x1600_RPDOMappingParameter = \{\n        \.numberOfMappedApplicationObjectsInPDO = )0x00,\n        \.applicationObject1 = 0x00000000", r"\g<1>0x01,\n        .applicationObject1 = 0x20040020", c)
# OD.c: object definitions
c = sub1(r"(    OD_obj_record_t o_1A03_TPDOMappingParameter\[9\];\n)",
         r"\1    OD_obj_var_t o_2000_counter;\n    OD_obj_var_t o_2001_testU8;\n    OD_obj_var_t o_2002_testU16;\n    OD_obj_var_t o_2003_testU32;\n    OD_obj_var_t o_2004_rpdoTarget;\n    OD_obj_var_t o_2010_blob;\n", c)
objs = """    },
    .o_2000_counter = {
        .dataOrig = &OD_RAM.x2000_counter,
        .attribute = ODA_SDO_RW | ODA_TPDO | ODA_MB,
        .dataLength = 4
    },
    .o_2001_testU8 = {
        .dataOrig = &OD_RAM.x2001_testU8,
        .attribute = ODA_SDO_RW,
        .dataLength = 1
    },
    .o_2002_testU16 = {
        .dataOrig = &OD_RAM.x2002_testU16,
        .attribute = ODA_SDO_RW | ODA_MB,
        .dataLength = 2
    },
    .o_2003_testU32 = {
        .dataOrig = &OD_RAM.x2003_testU32,
        .attribute = ODA_SDO_RW | ODA_MB,
        .dataLength = 4
    },
    .o_2004_rpdoTarget = {
        .dataOrig = &OD_RAM.x2004_rpdoTarget,
        .attribute = ODA_SDO_RW | ODA_RPDO | ODA_MB,
        .dataLength = 4
    },
    .o_2010_blob = {
        .dataOrig = &OD_RAM.x2010_blob[0],
        .attribute = ODA_SDO_RW,
        .dataLength = 200
    }
};
"""
c = sub1(r"\n    \}\n\};\n(\n\n/\*{10,}\n    Object dictionary\n)", "\n" + objs.replace("\\", "\\\\") + r"\1", c)
c = sub1(r"(    \{0x1A03, 0x09, ODT_REC, &ODObjs\.o_1A03_TPDOMappingParameter, NULL\},\n)",
         r"\1    {0x2000, 0x01, ODT_VAR, &ODObjs.o_2000_counter, NULL},\n    {0x2001, 0x01, ODT_VAR, &ODObjs.o_2001_testU8, NULL},\n    {0x2002, 0x01, ODT_VAR, &ODObjs.o_2002_testU16, NULL},\n    {0x2003, 0x01, ODT_VAR, &ODObjs.o_2003_testU32, NULL},\n    {0x2004, 0x01, ODT_VAR, &ODObjs.o_2004_rpdoTarget, NULL},\n    {0x2010, 0x01, ODT_VAR, &ODObjs.o_2010_blob, NULL},\n", c)
open(os.path.join(here, "OD.h"), "w").write(h)
open(os.path.join(here, "OD.c"), "w").write(c)
print("wrote OD.h OD.c")
