"""P0090, P0092: the enhanced build's own items in the graphics options, on the game's own Lua VM (hksvm.py).

A script stands in for the game's ui.uieditor.datasources and its options page: the same
DataSourceHelpers.ListSetup(name, listFunction, ...) giving a data source whose prepare calls the list function, and
pages of items of the same shape. sub_14202B490 runs between the two, as in UI_CoD_Init; then a page is opened and its
list written out as text. (The UI's own VM takes no source text, only the game's bytecode: test_ui_vm_takes_no_source
shows why the items are made with the C API. The test's VM is made to take it.)
"""
import struct

from unicorn.x86_const import UC_X86_REG_RCX

import syms
import test_lui_cod as L
from hksvm import LOADBUFFER, SHARING_SECURE, HksVM

HOOK = "?sub_14202B490@@YAXXZ"
GET = "UI_Model_GetModelFromPath"
ENTER, LEAVE = "Sys_EnterCriticalSection", "Sys_LeaveCriticalSection"

SOURCES = """
CoD = {PCUtil = {OptionsGenericCheckboxProperties = {name = "box"}, OptionsGenericSliderProperties = {name = "slider"},
              OptionsGenericDropdownProperties = {name = "drop"}}}
DataSources = {}
DataSourceHelpers = {}
setups = ""
function DataSourceHelpers.ListSetup(name, list, ...)
    setups = setups .. name .. ":" .. select("#", ...) .. ":" .. tostring((...)) .. " "
    return {prepare = function(...) return list(...) end}, "second"
end
"""
PAGES = """
local function item(var, widget)
    return {models = {label = var .. "_label", profileVarName = var, widgetType = widget}, properties = {name = "own"}}
end
function game(controller)
    seen = tostring(controller)
    return {item("r_mode", "dropdown"), item("cg_fov_default", "slider"), {models = {widgetType = "spacer"}},
            item("com_maxfps", "slider"), item("r_vsync", "checkbox"), item("com_drawFPS_PC", "checkbox")}
end
DataSources.Video, second = DataSourceHelpers.ListSetup("PC.OptionGraphicsVideo", game, true)
DataSources.Game = DataSourceHelpers.ListSetup("PC.OptionGraphicsGame", game, true, 5, nil)
DataSources.Advanced = DataSourceHelpers.ListSetup("PC.OptionGraphicsAdvanced", game, true)
DataSources.Mine = DataSourceHelpers.ListSetup("PC.OptionGraphicsVideo", LIST or game)
"""
SHOW = """
function show(list)
    if type(list) ~= "table" then return tostring(list) end
    local out = ""
    for i, v in ipairs(list) do
        out = out .. (type(v) == "table" and v.models and (v.models.profileVarName or v.models.widgetType) or tostring(v)) .. " "
    end
    return out
end
"""
GAME = "r_mode cg_fov_default spacer com_maxfps r_vsync com_drawFPS_PC "
OURS = "r_mode cg_fov_default cg_fovUserScale spacer com_maxfps r_vsync r_lateLatch com_drawFPS_PC "


def run(env, *scripts, sources=SOURCES, pages=PAGES, hook=True, values=(), info=0):
    """sources, the hook, pages, then each script; the globals asked for, as strings"""
    vm, out, locks = HksVM(env), [], []

    def install(vm):
        vm.mu.mem_write(syms.va("UI_luaVM"), struct.pack("<Q", vm.L))
        if info:
            vm.mu.mem_write(vm.L + 0xA0, struct.pack("<Q", vm.alloc(struct.pack("<ii", 0, info))))
        depth = vm.depth()
        yield env.dll.exports[HOOK], []
        assert vm.depth() == depth, "values left on the VM's stack"
        vm.mu.mem_write(vm.L + 0xA0, struct.pack("<Q", 0))
    steps = [vm.script(sources)] + ([install] if hook else []) + [vm.script(SHOW), vm.script(pages)]
    steps += [vm.script(s) for s in scripts] + [vm.value(v, out) for v in values]

    def lock(sign):
        return lambda mu: locks.append(sign * (mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF))
    before = bytes(env.machine.mu.mem_read(syms.va("UI_luaVM"), 8))
    try:
        vm.run(steps, fakes={GET: lambda mu: 1, ENTER: lock(1), LEAVE: lock(-1)})
    finally:
        env.machine.mu.mem_write(syms.va("UI_luaVM"), before)
    return out, locks


def test_items_added(env):
    page = "list = DataSources.Video.prepare(7); a = show(list); b = show(DataSources.Game.prepare(8))"
    (a, b, seen), _ = run(env, page, values=("a", "b", "seen"), hook=False)
    assert (a, b) == (GAME, GAME), (a, b)
    (a, b, seen), _ = run(env, page, values=("a", "b", "seen"))
    assert a == OURS, a
    assert b == GAME, b  # another page keeps its list
    assert seen == "8"


def test_item_fields(env):
    page = """
        local list = DataSources.Video.prepare(7)
        local function fields(i)
            local t, out = {}, ""
            for k, v in pairs(list[i].models) do t[#t + 1] = k .. "=" .. tostring(v) end
            table.sort(t)
            for _, v in ipairs(t) do out = out .. v .. "|" end
            return out .. list[i].properties.name
        end
        slider, box, theirs = fields(3), fields(7), fields(6)"""
    (slider, box, theirs), _ = run(env, page, values=("slider", "box", "theirs"))
    assert "profileVarName=cg_fovUserScale|widgetType=slider|slider" in slider, slider
    assert "highValue=2|" in slider and "lowValue=0.2" in slider and "label=Field of View Scale|" in slider, slider
    assert "|label=Late Latch|profileVarName=r_lateLatch|widgetType=dropdown|drop" in box, box
    assert box.startswith("datasource=EnhancedLateLatch|") and "lowValue" not in box, box
    assert theirs == "label=r_vsync_label|profileVarName=r_vsync|widgetType=checkbox|own", theirs


def test_dropdown_choices(env):
    """P0111: the late latch's three choices are a data source of the game's kind, made once however often the page opens"""
    page = """
        DataSources.Video.prepare(7)
        local first = DataSources.EnhancedLateLatch
        DataSources.Video.prepare(7)
        same = tostring(first == DataSources.EnhancedLateLatch)
        out = ""
        for i, v in ipairs(first.prepare(7)) do out = out .. v.models.value .. "=" .. v.models.valueDisplay .. "|" end
        again = tostring(#first.prepare(7))"""
    (same, out, again, setups), _ = run(env, page, values=("same", "out", "again", "setups"))
    assert (same, out, again) == ("true", "0=Off|1=CPU|2=GPU (Vulkan)|", "3"), (same, out, again)
    assert setups.count("PC.EnhancedLateLatch:1:true ") == 1, setups


def test_advanced_page(env):
    """P0092, P0103: the renderer and the low latency mode, at the end of the other tab and only there. The page has 14 rows, all used: the second takes an empty one's place."""
    page = """
        list = DataSources.Advanced.prepare(7)
        a = show(list) .. show(DataSources.Advanced.prepare(7))
        item = list[#list - 1].models
        b = item.label .. "|" .. item.profileVarName .. "|" .. item.widgetType .. "|" .. item.lowValue .. "|" .. item.highValue
        c = list[#list - 1].properties.name .. "|" .. item.description"""
    (a, b, c), _ = run(env, page, values=("a", "b", "c"))
    assert a == (GAME.replace("spacer ", "") + "r_vulkan r_lowLatency ") * 2, a
    assert b == "Vulkan Renderer|r_vulkan|checkbox|0|1" and c.startswith("box|Draws with Vulkan"), (b, c)


def test_listsetup_passes_everything_on(env):
    (want, w2), _ = run(env, hook=False, values=("setups", "second"))
    (got, g2), _ = run(env, values=("setups", "second"))
    assert got == want == "PC.OptionGraphicsVideo:1:true PC.OptionGraphicsGame:3:true " \
        "PC.OptionGraphicsAdvanced:1:true PC.OptionGraphicsVideo:0:nil ", got
    assert g2 == w2 == "second"
    # arguments that aren't what the pages give keep their types
    odd = "DataSourceHelpers.ListSetup = function(n, f) kinds = type(n) .. type(f) end"
    for call, want in (("5, game", "numberfunction"), ("nil", "nilnil"), ("'PC.OptionGraphicsVideo', 6", "stringnumber")):
        pages = f"game = print; DataSourceHelpers.ListSetup({call})"
        (kinds,), _ = run(env, sources=SOURCES + odd, pages=pages, values=("kinds",))
        assert kinds == want, (call, kinds)


def test_page_opened_again(env):
    """Each opening adds the items once: to a new list, and to one the page keeps and returns again."""
    twice = "DataSources.Video.prepare(0); a = show(DataSources.Video.prepare(0))"
    (a,), _ = run(env, twice, values=("a",))
    assert a == OURS, a
    keep = "kept = game(0); LIST = function() return kept end\n" + PAGES.split("DataSources.Video", 1)[1]
    pages = PAGES.replace("DataSources.Video, second", "kept = game(0)\nLIST = function() return kept end\nDataSources.Video, second")
    (a,), _ = run(env, "DataSources.Mine.prepare(0); a = show(DataSources.Mine.prepare(0))", pages=pages, values=("a",))
    assert a == OURS, a


def test_other_versions_of_the_page(env):
    """A page without the items ours go below gets them at its end; one that gives no list is passed through."""
    for body, want in (("{}", "cg_fovUserScale r_lateLatch "), ("{{models = {profileVarName = 5}}, 3, 'x'}",
                                                               "5 3 x cg_fovUserScale r_lateLatch "),
                       ("nil", "nil"), ("'text'", "text")):
        pages = f"LIST = function() return {body} end\n" + PAGES
        (a,), _ = run(env, "a = show(DataSources.Mine.prepare(0))", pages=pages, values=("a",))
        assert a == want, (body, a)


def test_errors_never_reach_the_page(env):
    """Whatever breaks in ours, the page shows the game's list, whole."""
    breaks = {"no properties": ("CoD.PCUtil = {}", GAME), "no CoD": ("CoD = nil", GAME),
              "no table.insert": ("table = {}", GAME), "insert fails": ("table.insert = function() error('no') end", GAME),
              "one widget's properties": ("CoD.PCUtil.OptionsGenericSliderProperties = nil",
                                          OURS.replace("cg_fovUserScale ", "")),
              "error object": ("setmetatable(CoD, {__index = function() error({}) end}); CoD.PCUtil = nil", GAME)}
    for name, (script, want) in breaks.items():
        (a,), _ = run(env, script, "a = show(DataSources.Video.prepare(0))", values=("a",))
        assert a == want, (name, a)


def test_the_pages_own_errors_are_its_own(env):
    pages = "LIST = function() error('theirs', 0) end\n" + PAGES
    (a,), _ = run(env, "local ok, m = pcall(DataSources.Mine.prepare, 0); a = tostring(ok) .. m", pages=pages, values=("a",))
    assert a == "falsetheirs", a


def test_unexpected_sources(env):
    """Without the ListSetup we know, nothing is changed and nothing breaks."""
    for sources in (SOURCES.replace("DataSourceHelpers.ListSetup(name", "Other(name"), "x = 1",
                    "DataSourceHelpers = 4", "setmetatable(_G, {__index = function() error('strict') end})"):
        (a,), _ = run(env, sources=sources, pages="a = tostring(rawget(_G, 'DataSourceHelpers') ~= nil)", values=("a",))
        assert a in ("true", "false")


def test_vm_lock(env):
    for info, want in ((0, 0x3C), (0x4D, 0x4D)):
        _, locks = run(env, info=info)
        assert locks == [want, -want], (info, locks)


def test_ui_vm_takes_no_source(env):
    vm, out = HksVM(env, SHARING_SECURE), []

    def load(vm):
        text = b"a = 1"
        status = yield LOADBUFFER, [vm.L, vm.u64(vm.L + 0x10) + 0x568, vm.alloc(text + b"\0"), len(text),
                                    vm.alloc(b"test\0")]
        out.append((status & 0xFFFFFFFF, (yield from vm._string(-1))))
    vm.run([load])
    assert out[0][0] and "Attempt to load source code into a secure state" in out[0][1], out


def test_scoreboard_models_unchanged(env):
    """The function's own work, on every differential input: the original's calls and writes, before ours."""
    fakes = {ENTER: lambda mu: None, LEAVE: lambda mu: None, "hks_pushnamedcclosure": lambda mu: None,
             "hksi_lua_pcall": lambda mu: 0}
    observe = L.CASES[0]["observe"] | {"hksi_lua_pcall": "qiii"}
    names = {va: name for name in observe for va in env.at(name)}  # a function may be the original's or, reconstructed, ours

    def calls(result):
        return [(names[c[0]], *c[1:]) for c in result[3]]
    for inp in L.inputs():
        def setup(w):
            inp["setup"](w)
            w.u64(syms.va("UI_luaVM"), w.alloc(b"\0" * 0x100))
        want = env.call(HOOK, [], "void", setup, inp["fakes"] | fakes, observe, original=True)
        got = env.call(HOOK, [], "void", setup, inp["fakes"] | fakes, observe)
        assert calls(got)[:-1] == calls(want) and calls(got)[-1][0] == "hksi_lua_pcall", inp
        assert {a: b for a, b in got[2].items() if 0x140000000 <= a < 0x180000000} == want[2]


def test_reset_to_default(env):
    """P0091: the page's reset also resets ours, after the game's and before the values are stored in the profile."""
    import test_hardware_profile as P
    ours = {P.fnv("r_lateLatch"): 0x1111, P.fnv("cg_fovUserScale"): 0x2222, P.fnv("r_vulkan"): 0x3333, P.fnv("r_lowLatency"): 0x4444}
    sync = "?HardwareProfile_SyncWithDvars@@YAX_N@Z"
    observe = {"Dvar_Reset": "qi", "sub_141DA9940": "b", sync: "b"}
    for inp in P.reset_cases():
        for known in (ours, {}):  # and nothing for a dvar that isn't there
            fakes = inp["fakes"] | {sync: lambda mu: None, "Dvar_FindVar": lambda mu: known.get(
                mu.reg_read(UC_X86_REG_RCX) & 0xFFFFFFFF, 0)}
            want = env.call(P.RESET, inp["args"], "int", inp["setup"], fakes, observe, original=True)
            got = env.call(P.RESET, inp["args"], "int", inp["setup"], fakes, observe)
            names = {va: name for name in observe for va in env.at(name)}  # the DLL has its own copy of some
            want_calls, calls = ([(names.get(c[0], c[0]), *c[1:]) for c in r[3]] for r in (want, got))
            assert calls == want_calls[:-1] + [("Dvar_Reset", d, 0) for d in known.values()] + want_calls[-1:], calls
            assert got[0] == want[0] == 0
