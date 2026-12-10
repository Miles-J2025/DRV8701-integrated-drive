from hashlib import sha256
from pathlib import Path
import json

from elftools.elf.elffile import ELFFile


def read_hex(path):
    data, base = {}, 0
    lines = path.read_text(encoding="ascii").splitlines()
    for index, line in enumerate(lines):
        assert line.startswith(":")
        record = bytes.fromhex(line[1:])
        count, offset, kind = record[0], int.from_bytes(record[1:3], "big"), record[3]
        assert len(record) == count + 5 and sum(record) % 256 == 0
        payload = record[4:-1]
        if kind == 0:
            for i, value in enumerate(payload, base + offset):
                assert i not in data
                data[i] = value
        elif kind == 1:
            assert count == 0 and index == len(lines) - 1
            return data
        elif kind in (2, 4):
            assert count == 2
            base = int.from_bytes(payload, "big") << (4 if kind == 2 else 16)
        else:
            assert kind in (3, 5) and count == 4
    raise ValueError("missing Intel HEX EOF")


def bounds(start, size):
    return {"start": f"0x{start:08X}", "end_exclusive": f"0x{start + size:08X}", "bytes": size}


def inspect(directory, name, flash_limit):
    base = Path(directory) / name
    paths = {kind: base.with_suffix("." + kind) for kind in ("map", "axf", "hex")}
    files = {}
    for kind, path in paths.items():
        data = path.read_bytes()
        files[kind] = {"path": path.as_posix(), "bytes": len(data), "sha256": sha256(data).hexdigest()}
    hex_data = read_hex(paths["hex"])
    assert min(hex_data) == 0x08000000 and max(hex_data) < flash_limit
    with paths["axf"].open("rb") as stream:
        elf = ELFFile(stream)
        assert elf["e_machine"] == "EM_ARM" and elf["e_type"] == "ET_EXEC"
        assert elf.get_section_by_name(".symtab") is not None
        sections = {}
        for section in elf.iter_sections():
            start, size = section["sh_addr"], section["sh_size"]
            if section["sh_flags"] & 2 and size:
                assert ((0x08000000 <= start < start + size <= flash_limit) or
                        (0x20000000 <= start < start + size <= 0x20005000))
                sections[section.name] = bounds(start, size)
        load_segments = []
        elf_data = {}
        for segment in elf.iter_segments():
            if segment["p_type"] == "PT_LOAD":
                start = segment["p_paddr"]
                load_segments.append(bounds(start, segment["p_filesz"]))
                elf_data.update(enumerate(segment.data(), start))
        assert hex_data == elf_data, "HEX payload differs from AXF PT_LOAD bytes"
    return {
        "files": files,
        "sections": sections,
        "load_segments": load_segments,
        "hex": {**bounds(min(hex_data), max(hex_data) + 1 - min(hex_data)),
                "payload_bytes": len(hex_data), "matches_axf_load_bytes": True},
    }


results = {
    "car": inspect("车载电驱_v1.6.0_Keil5/Objects", "DRV8701_F103", 0x0800F800),
    "handheld": inspect("Handheld_F103/工程/build", "Handheld_F103", 0x08010000),
}
print(json.dumps(results, ensure_ascii=False, indent=2))
