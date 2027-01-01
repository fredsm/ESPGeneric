"""Firmware-owned scalar budgets. No capacity percentages are resolved on the host."""
from tools.board_profiles import require, slug

UNITS = {"internal": "bytes", "psram": "bytes", "storage": "bytes",
         "handles": "count", "queue": "count", "buffers": "bytes"}

PRESSURE = {"free_percent": 13, "recover_free_percent": 20,
            "largest_percent": 25, "recover_largest_percent": 35, "recovery_ms": 1000}

# Provider module, smallest safe operating unit, physical ceiling.
PROVIDERS = {
    ("buffers", "private"): ("device-lock", 0, 1048576),
    ("buffers", "scanout"): ("display", 0, 4 * 1024 * 1024),
    ("buffers", "render"): ("ui-render", 3, 512),
    ("buffers", "https"): ("management-https", 1, 1024),
    ("buffers", "ota"): ("ota-https", 256, 1024),
    ("handles", "interfaces"): ("network", 0, 3),
    ("handles", "sessions"): ("management-https", 0, 1),
    ("queue", "refresh"): ("ui-render", 1, 16),
    ("queue", "input"): ("ui-input", 1, 8),
    ("queue", "automation"): ("automation", 0, 8),
}

UINT64_MAX = (1 << 64) - 1


def validate_rule(rule, unit, category):
    lo, hi = "min_" + unit, "max_" + unit
    required = {lo, hi, "preferred_percent"}
    optional = {"priority", "mandatory"} | ({"members"} if category else set())
    require(isinstance(rule, dict) and required <= rule.keys() <= required | optional,
            f"invalid {unit} budget fields")
    for key, limit in ((lo, UINT64_MAX), (hi, UINT64_MAX), ("preferred_percent", 100),
                       ("priority", 255)):
        value = rule.get(key, 0)
        require(type(value) is int and 0 <= value <= limit, f"invalid budget {key}")
    require(rule[lo] <= rule[hi], "budget minimum exceeds maximum")
    require(type(rule.get("mandatory", False)) is bool and
            (not rule.get("mandatory") or rule[lo]), "mandatory budget needs positive minimum")
    return rule[lo], rule[hi]


def validate_resources(resources, selected=None, board=None):
    require(isinstance(resources, dict) and resources.keys() <= UNITS.keys() | {"flash", "cpu", "pressure"}, "invalid resource pools")
    for pool, categories in resources.items():
        if pool == "pressure":
            require(isinstance(categories, dict) and categories.keys() == PRESSURE.keys() and
                    all(type(v) is int for v in categories.values()) and
                    1 <= categories["free_percent"] < categories["recover_free_percent"] <= 100 and
                    1 <= categories["largest_percent"] < categories["recover_largest_percent"] <= 100 and
                    1 <= categories["recovery_ms"] <= 60000, "invalid pressure thresholds or recovery delay")
            continue
        if pool == "flash":
            from tools.flash_layout import validate_flash
            validate_flash(categories)
            continue
        if pool == "cpu":
            require(isinstance(categories, dict) and categories.keys() == {"slice_us", "max_batch"}
                    and type(categories["slice_us"]) is int and 1 <= categories["slice_us"] <= 10000
                    and type(categories["max_batch"]) is int and 1 <= categories["max_batch"] <= 8,
                    "invalid cooperative CPU window")
            continue
        unit = UNITS[pool]
        require(isinstance(categories, dict) and 0 < len(categories) <= 65535, "invalid categories")
        seen = set()
        reserve = categories.get("reserve_bytes", 0)
        require(type(reserve) is int and 0 <= reserve <= 0xffffffff, "invalid memory reserve")
        total = reserve
        if "reserve_bytes" in categories:
            require(pool in ("internal", "psram", "storage") and len(categories) > 1, "reserve requires memory categories")
        for name, category in categories.items():
            if name == "reserve_bytes":
                continue
            require(slug(name), "invalid category name")
            floor, limit = validate_rule(category, unit, True)
            provider = PROVIDERS.get((pool, name))
            if pool == "buffers":
                require(provider, "unknown buffer provider")
            if provider:
                module, baseline, cap = provider
                require((name == "private" or not category.get("members")) and baseline <= floor and limit <= cap and
                        (selected is None or module in selected or (name == "ota" and "ota-stream" in selected)),
                        "invalid or unavailable service budget")
                if name == "scanout" and selected is not None:
                    require({"lcd-rgb", "lcd-dsi"}.intersection(selected), "scanout requires RGB or DSI")
                if name == "ota":
                    require(floor % 16 == limit % 16 == 0, "unaligned OTA bounds")
            ceiling = {("queue", "events"): 8, ("queue", "tools"): 2,
                       ("handles", "files"): 4, ("storage", "transfer"): 4096,
                       ("storage", "cache"): 4096}.get((pool, name))
            tool_slots = (pool, name) == ("queue", "tools")
            if ceiling and (tool_slots or not category.get("members")):
                require(limit <= ceiling and (name != "transfer" or floor >= 1), "invalid provider ceiling")
            if (ceiling or (pool, name) == ("storage", "volume")) and (tool_slots or not category.get("members")):
                if selected is not None and pool in ("handles", "storage"):
                    require("storage" in selected, "storage limits require storage")
                if selected is not None and name == "tools":
                    require("tool-runtime" in selected, "tool limit requires tools")
            members = category.get("members", {})
            require(isinstance(members, dict), "invalid budget members")
            mandatory = 0
            for tool, rule in members.items():
                require(slug(tool) and tool not in seen, "invalid or duplicate resource member")
                lo, hi = validate_rule(rule, unit, False)
                if (pool, name) == ("buffers", "private"):
                    require(tool in {"vault", "idwallet"} and (selected is None or tool in selected),
                            "private members require selected Vault or IDWallet")
                elif tool_slots:
                    require(tool.startswith("tool-") and tool[5:].isascii() and tool[5:].isdigit(),
                            "use tool-<numeric id> for individual slots")
                    require(0 < len(tool[5:]) <= 5 and 1 <= int(tool[5:]) <= 65535 and
                            tool[5] != "0", "invalid tool id")
                    require(hi <= 1, "a tool can only occupy one slot")
                elif selected is not None:
                    require(tool in selected, f"unselected resource member: {tool}")
                seen.add(tool)
                require(hi <= limit, "member exceeds category maximum")
                if rule.get("mandatory"):
                    mandatory += lo
            require(mandatory <= limit, "mandatory minima exceed category maximum")
            total += max(floor, mandatory) if category.get("mandatory") or mandatory else 0
            if pool == "psram" and board is not None and limit:
                require(board["memory"]["psram_mb"], "PSRAM budget requires enabled PSRAM")
        require(len(seen) + len(categories) <= 65535 and total <= UINT64_MAX, "pool budget overflow")
        if pool == "psram" and board is not None:
            require(total <= board["memory"]["psram_mb"] * 1048576,
                    "mandatory minima exceed configured PSRAM")


def adaptive_defines(resources):
    """Compile settings only. Runtime providers supply the live bases."""
    lines = []
    if resources.keys() - {"flash"}:
        lines.append("#define EG_WORK_MONITOR 1")
        for name, value in sorted(resources.get("pressure", PRESSURE).items()):
            lines.append(f"#define EG_PRESSURE_{name.upper()} {value}u")
        for pool in ("internal", "psram"):
            reserve = resources.get(pool, {}).get("reserve_bytes", 0)
            lines.append(f"#define EG_PRESSURE_{pool.upper()}_RESERVE {reserve}u")
    for pool, names in (("storage", ("volume", "transfer", "cache")),
                        ("handles", ("files", "interfaces", "sessions")),
                        ("buffers", ("render", "https", "ota", "scanout")),
                        ("queue", ("events", "tools", "automation", "input", "refresh"))):
        for name in names:
            rule = resources.get(pool, {}).get(name)
            if not rule or (name != "tools" and rule.get("members")):
                continue
            unit = UNITS[pool]
            prefix = "EG_LIMIT_" + name.upper()
            lines += [f'#define {prefix}_MIN {rule["min_" + unit]}ULL',
                      f'#define {prefix}_MAX {rule["max_" + unit]}ULL',
                      f'#define {prefix}_PCT {rule["preferred_percent"]}u']
    if "scanout" in resources.get("buffers", {}):
        reserve = resources.get("psram", {}).get("reserve_bytes", 0)
        lines.append(f"#define EG_SCANOUT_PROTECTED {reserve}ULL")
    queue = resources.get("queue", {})
    members = queue.get("tools", {}).get("members", {})
    if members:
        parent = sum(1 + len(rule.get("members", {})) for name, rule in queue.items() if name < "tools")
        lines.append(f"#define EG_TOOL_PARENT {parent}")
        lines.append("#define EG_TOOL_MEMBERS(X) " + " ".join(
            f"X({key[5:]}, {parent + i})" for i, key in enumerate(sorted(members), 1)))
    if "storage" in resources:
        storage = resources["storage"]
        if "reserve_bytes" in storage or "volume" in storage:
            lines.append(f'#define EG_STORAGE_RESERVE {storage.get("reserve_bytes", 0)}ULL')
    if "cpu" in resources:
        lines += [f'#define EG_CPU_SLICE_US {resources["cpu"]["slice_us"]}u',
                  f'#define EG_CPU_MAX_BATCH {resources["cpu"]["max_batch"]}u']
    return lines


def generated_resources(resources):
    """One contiguous immutable table per pool. Row zero of each category is direct use."""
    lines = ['#include "eg_resource_budget.h"']
    for pool, categories in sorted(resources.items()):
        unit = UNITS[pool]
        lines.append(f"static const eg_budget_rule_t rules_{pool}[] = {{")
        groups = sorted((k, v) for k, v in categories.items() if k != "reserve_bytes")
        for cid, (name, category) in enumerate(groups, 1):
            rows = [(name, category)] + sorted(category.get("members", {}).items())
            for mid, (label, rule) in enumerate(rows):
                priority = rule.get("priority", category.get("priority", 0))
                mandatory = "true" if rule.get("mandatory") else "false"
                lines.append(f'    {{ "{label}", UINT64_C({rule["min_" + unit]}), '
                             f'UINT64_C({rule["max_" + unit]}), {cid}, {mid}, '
                             f'{rule["preferred_percent"]}, {priority}, {mandatory} }},')
        lines.append("};")
    lines.append("const eg_budget_config_t eg_budget_config = {")
    for pool in sorted(resources):
        unit = UNITS[pool].upper()
        lines.append(f"    [EG_POOL_{pool.upper()}] = {{ rules_{pool}, "
                     f"sizeof(rules_{pool}) / sizeof(*rules_{pool}), EG_RESOURCE_{unit} }},")
    lines.append("};")
    return "\n".join(lines) + "\n"
