#!/usr/bin/env python3
"""Suggested changes for the lines `frl port` cannot compile: the register accesses that have one certain HAL call.

  suggest(errors, files)   errors: the check pass's error records (file, line, msg, abs); files: the project's own .c and .h files
                           (where timer handles and declarations are looked up). Returns {"patches": [...], "person": [...]}.
  unified_diff(patches, root, context)   one unified diff, paths relative to the project folder, for `patch -p1`.
  apply_copies(patches, root, outdir)    writes patched COPIES of the affected files under outdir (the project is never edited).

Only these rewrites are made, and only for a line the compiler already rejected:
  USARTx->DR              read -> RDR, plain write -> TDR (the layer carries both, REGISTERS.md)
  GPIOx->BSRR / BRR       set or reset mask -> HAL_GPIO_WritePin (only when the value is shown to be a set mask or a `<< 16` reset mask)
  GPIOx->ODR              |= mask, &= ~mask, ^= mask -> HAL_GPIO_WritePin / HAL_GPIO_TogglePin
  GPIOx->IDR & PIN        one pin -> HAL_GPIO_ReadPin
  TIMx->CCRn / ARR / CNT  plain read or write -> __HAL_TIM_GET/SET_COMPARE / AUTORELOAD / COUNTER on the project's own handle for that timer
  TIMx->SR / CR1 / DIER   the update-flag test or clear, CEN set or clear, UIE clear -> __HAL_TIM_GET_FLAG / CLEAR_FLAG / ENABLE / DISABLE / DISABLE_IT on the project's own handle
  RCC->xxxENR |= bits, SET_BIT(RCC->xxxENR, bits)    clock enable of GPIO ports, AFIO and the peripherals the layer has a clock gate for -> __HAL_RCC_<X>_CLK_ENABLE() (the layer powers peripherals on itself)
  NULL where an integer goes   the token the compiler points at (column) -> 0
  a C library name with no header (malloc, memset, printf ...)   one #include of its header before the file's first #include
  a register access inside a macro (#define Set_RS PORT->BSRR = PIN;)   the same rewrite, on the #define line (the compiler's "expanded from macro" note names it), once for every use
Everything else is listed as "needs a person" with a one-line reason; CRL and CRH pin configuration never gets a patch, its reason shows the pins and modes a literal line sets.
A suggestion compiles against the layer; nothing here has run on a board."""
import difflib, os, re
import verdict

HEX16 = 0xFFFF
CHAIN = r"[A-Za-z_]\w*(?:\s*(?:->|\.)\s*[A-Za-z_]\w*)*?"
ACC = re.compile(r"(?<![\w.>])(" + CHAIN + r")\s*->\s*(DR|BSRR|BRR|ODR|IDR|CRL|CRH|CCR[1-4]|ARR|CNT|SR|CR1|DIER|EGR)\b")
LAYER = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMMENTS = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)
COMPOUND = re.compile(r"\s*(<<=|>>=|[-+*/%&|^]=|\+\+|--)")
PLAIN_ASSIGN = re.compile(r"\s*=(?!=)")


# ---------------------------------------------------------------- text helpers
def read_text(path):
    with open(path, "rb") as f: return f.read().decode("latin-1")          # lossless: every byte comes back as it went in


def split_lines(text):
    """Lines with their endings, split on newline only: str.splitlines also splits on bytes that sit inside UTF-8 characters (0x85, 0x1c to 0x1e) once the text is read as latin-1, which would shift every line number."""
    return re.findall(r"[^\n]*\n|[^\n]+", text)


def split_eol(line):
    m = re.search(r"(\r\n|\n|\r)$", line)
    return (line[:m.start()], m.group(1)) if m else (line, "")


def find_close(s, i, open_c="(", close_c=")"):
    """Index of the bracket that closes the one at s[i], or None."""
    d = 0
    for k in range(i, len(s)):
        if s[k] == open_c: d += 1
        elif s[k] == close_c:
            d -= 1
            if d == 0: return k
    return None


def stmt_end(s, i):
    """Index of the `;` that ends the statement starting at s[i] (depth 0, outside strings), or None."""
    d, k, q = 0, i, None
    while k < len(s):
        c = s[k]
        if q:
            if c == "\\": k += 1
            elif c == q: q = None
        elif c in "\"'": q = c
        elif c in "([{": d += 1
        elif c in ")]}":
            d -= 1
            if d < 0: return None
        elif c == ";" and d == 0: return k
        k += 1
    return None


def strip_parens(e):
    e = e.strip()
    while e.startswith("(") and find_close(e, 0) == len(e) - 1: e = e[1:-1].strip()
    return e


def top_level(e):
    """e with everything inside brackets blanked, so an operator test sees only depth 0."""
    out, d = [], 0
    for c in e:
        if c in "([": d += 1; out.append(" ")
        elif c in ")]": d -= 1; out.append(" ")
        else: out.append(c if d == 0 else " ")
    return "".join(out)


def split_top(e, op):
    """Split e on a single-character operator at depth 0 (not `||` or `&&`)."""
    parts, d, cur = [], 0, []
    for k, c in enumerate(e):
        if c in "([": d += 1
        elif c in ")]": d -= 1
        if c == op and d == 0 and e[k - 1:k] != op and e[k + 1:k + 2] != op and e[k + 1:k + 2] != "=" : parts.append("".join(cur)); cur = []
        else: cur.append(c)
    parts.append("".join(cur))
    return parts


# ---------------------------------------------------------------- what the project declares
class Facts:
    """Handles, pin labels and integer declarations read from the project's own files."""
    def __init__(self, files):
        self.text = "\n".join(COMMENTS.sub(" ", read_text(f)) for f in files if os.path.exists(f))
        self.handles = {}
        for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\.\s*Instance\s*=\s*(TIM\d+)\s*;", self.text): self.handles.setdefault(m.group(2), set()).add(m.group(1))
        for m in re.finditer(r"\bTIM_HandleTypeDef\s+([A-Za-z_]\w*)\s*=\s*\{\s*\.\s*Instance\s*=\s*(TIM\d+)\s*[,}]", self.text): self.handles.setdefault(m.group(2), set()).add(m.group(1))

    def no_handle(self, tim):
        """Why a timer has no handle to call through."""
        if tim in self.handles: return f"more than one timer handle for {tim}"
        if re.search(r"\bLL_TIM_\w+\s*\(\s*" + tim + r"\b", self.text): return f"{tim} is set through LL_TIM_* calls and has no HAL handle in the project; the layer's LL_TIM_* calls are stand-ins"
        return f"no timer handle for {tim} in the project (no `h.Instance = {tim}`); it is set through registers only"

    def handle(self, tim):
        hs = self.handles.get(tim, set())
        return next(iter(hs)) if len(hs) == 1 else None

    def pin_define(self, name):
        m = re.search(r"^\s*#\s*define\s+" + re.escape(name) + r"\s+\(?\s*((?:LL_)?GPIO_PIN_(?:\d+|All|ALL))\s*\)?\s*(?:$|/)", self.text, re.M)
        return m.group(1) if m else None

    def decl_width(self, name):
        """16 when every declaration of `name` in the project is uint16_t or uint8_t, None when none is or the types disagree."""
        narrow = re.search(r"\b(?:uint16_t|uint8_t|u16|u8|int16_t|int8_t)\s+(?:\w+\s*,\s*)*\*?\s*" + re.escape(name) + r"\b(?!\s*\()", self.text)
        wide = re.search(r"\b(?:uint32_t|int32_t|uint64_t|int|unsigned|long|size_t)\s+(?:\w+\s*,\s*)*\*?\s*" + re.escape(name) + r"\b(?!\s*\()", self.text)
        return 16 if narrow and not wide else None


def known16(e, facts):
    """True when e is shown to be a value below 0x10000: a pin label, a pin macro, a 16-bit declaration, a literal, or a mask with 0xFFFF."""
    e = strip_parens(e)
    m = re.match(r"\(\s*(uint32_t|uint16_t|uint8_t|unsigned|int)\s*\)\s*(.+)$", e)
    if m:
        return True if m.group(1) in ("uint16_t", "uint8_t") else known16(m.group(2), facts)
    if re.fullmatch(r"0[xX][0-9A-Fa-f]+[uUlL]*", e) or re.fullmatch(r"\d+[uUlL]*", e):
        return int(re.sub(r"[uUlL]+$", "", e), 0) <= HEX16
    if re.fullmatch(r"(LL_)?GPIO_PIN_(\d+|All|ALL)", e): return True      # ST's pin masks, HAL or LL: one bit of 0 to 15, or all sixteen (the layer defines LL_GPIO_PIN_n as 1u<<n)
    if re.fullmatch(r"\w+_(Pin|PIN)", e) and facts.pin_define(e): return True
    parts = split_top(e, "|")
    if len(parts) > 1: return all(known16(p, facts) for p in parts)
    amp = split_top(e, "&")
    if len(amp) == 2 and any(re.fullmatch(r"0[xX][0-9A-Fa-f]+[uUlL]*", strip_parens(p)) and int(re.sub(r"[uUlL]+$", "", strip_parens(p)), 0) <= HEX16 for p in amp): return True
    m = re.fullmatch(r"(?:[A-Za-z_]\w*\s*(?:->|\.)\s*)*([A-Za-z_]\w*)", e)
    if m and facts.decl_width(m.group(1)): return True
    return False


def single_pin(e, facts):
    e = strip_parens(e)
    return bool(re.fullmatch(r"(LL_)?GPIO_PIN_\d+", e) or (re.fullmatch(r"\w+_(Pin|PIN)", e) and re.fullmatch(r"(LL_)?GPIO_PIN_\d+", facts.pin_define(e) or "")))


def mask_arg(e, facts):
    e = e.strip()
    return e if known16(e, facts) else "(uint16_t)(" + strip_parens(e) + ")"


# ---------------------------------------------------------------- the rewrites of one line
class Fail(Exception): pass


def prefix_ok(s, start):
    """True when a statement may begin at s[start]: line start, after `;`, `{`, `}`, `)` of a condition, or `else`."""
    p = s[:start].rstrip()
    return p == "" or p[-1] in ";{})" or re.search(r"\b(else|do)$", p) is not None


def operand_before_amp(s, k):
    p = s[:k].rstrip()
    return bool(p) and (p[-1].isalnum() or p[-1] in "_]")           # `)` could close a cast, `(void *)&x`: not taken as an operand


def expr_place(s, start, stop):
    """None when a value read at s[start:stop] sits where a parenthesised replacement fits, else why not."""
    q, nxt = s[:start].rstrip(), s[stop:].lstrip()
    if not (q == "" or q[-1] in "(,;{}?:" or q.endswith(("&&", "||")) or re.search(r"\breturn$", q) or (q[-1] == "=" and q[-2:-1] not in ("=", "!", "<", ">"))): return "read inside an expression the rewrite cannot place"
    if not (nxt[:1] in (")", ";", ",", "?", "}") or nxt.startswith(("&&", "||"))): return "read followed by an operator that binds to the mask"
    return None


TIM_FLAG = {"SR": r"TIM_SR_UIF(?:_Msk)?", "CR1": r"TIM_CR1_CEN(?:_Msk)?", "DIER": r"TIM_DIER_UIE(?:_Msk)?"}


def tim_status(s, m, after, reg, handle, comp, plain, top):
    """(replacement text, index after the replaced span, kind) for TIMx->SR, CR1, DIER or EGR on a known handle. Raises Fail(reason).
    Only these have a macro in the layer that does the same thing (stm32_hal_mspm0.h): the update-flag test and clear, CEN set and clear, UIE clear."""
    if reg == "EGR": raise Fail("EGR generates an update event: the layer has no macro for it")
    flag = TIM_FLAG[reg]
    if reg == "SR" and not (comp or plain):
        am = re.match(r"\s*&\s*(" + flag + r")\b", after)
        if not am: raise Fail("SR read that does not test the update flag alone")
        why = expr_place(s, m.start(), m.end() + am.end())
        if why: raise Fail("SR " + why)
        return f"(__HAL_TIM_GET_FLAG({handle}, TIM_FLAG_UPDATE) ? 1U : 0U)", m.end() + am.end(), "TIM SR flag"
    if not (comp or plain): raise Fail(f"{reg} read: no macro reads it")
    if not top or not prefix_ok(s, m.start()): raise Fail(f"{reg} write inside a larger expression")
    end = stmt_end(s, m.end())
    if end is None: raise Fail("statement runs over more than one line")
    opm = comp or plain; op = opm.group(0).strip()
    rhs = s[m.end() + opm.end():end].strip()
    if re.search(r"/\*|//", rhs) or ACC.search(rhs): raise Fail("comment or another register access inside the statement")
    neg = re.fullmatch(r"~\s*\(?\s*(" + flag + r")\s*\)?", rhs) is not None
    setb = re.fullmatch(r"\(?\s*(" + flag + r")\s*\)?", rhs) is not None
    if reg == "SR":
        if op in ("&=", "=") and neg: return f"__HAL_TIM_CLEAR_FLAG({handle}, TIM_FLAG_UPDATE);", end + 1, "TIM SR flag"
        raise Fail("SR written other than as a clear of the update flag alone")
    if reg == "CR1":
        if op == "|=" and setb: return f"__HAL_TIM_ENABLE({handle});", end + 1, "TIM CR1 CEN"
        if op == "&=" and neg: return f"__HAL_TIM_DISABLE({handle});", end + 1, "TIM CR1 CEN"
        raise Fail("CR1 written other than as a set or clear of CEN alone")
    if op == "&=" and neg: return f"__HAL_TIM_DISABLE_IT({handle}, TIM_IT_UPDATE);", end + 1, "TIM DIER UIE"
    if op == "|=" and setb: raise Fail("DIER update-interrupt enable: the layer's __HAL_TIM_ENABLE_IT also enables the timer's NVIC line, which the ST line does not")
    raise Fail("DIER written other than as a clear of UIE alone")


CR_PIN = re.compile(r"GPIO_CR([LH])_(CNF|MODE)(\d+)(?:_([01]))?")
MODE_SPEED = {1: "10 MHz", 2: "2 MHz", 3: "50 MHz"}
CNF_OUT = {0: "general push-pull", 1: "general open-drain", 2: "alternate push-pull", 3: "alternate open-drain"}
CNF_IN = {0: "analog", 1: "floating", 2: "pull-up or pull-down", 3: "reserved"}


def nibble_text(n):
    mode, cnf = n & 3, n >> 2
    return f"input, {CNF_IN[cnf]}" if mode == 0 else f"output {MODE_SPEED[mode]}, {CNF_OUT[cnf]}"


def decode_crx(s, m, chain, reg, comp, plain):
    """The reason text for GPIOx->CRL or CRH: the pins and modes the line sets when they are named or literal. Never a patch: HAL_GPIO_Init takes a mode, speed and pull the program decides."""
    pm = re.fullmatch(r"GPIO([A-K])", chain.strip())
    pre = "P" + pm.group(1) if pm else chain.strip()
    generic = "pin mode word: the mode, speed and pull come from run-time values or a combination of lines, so HAL_GPIO_Init needs a person's choice"
    opm = comp or plain
    if not opm: return reg + " read: no HAL call reads the pin modes back"
    end = stmt_end(s, m.end())
    if end is None: return generic
    op = opm.group(0).strip(); rhs = s[m.end() + opm.end():end].strip()
    if re.search(r"/\*|//", rhs): return generic
    base = 0 if reg == "CRL" else 8
    neg = op == "&=" and rhs.startswith("~")
    body = strip_parens(rhs[1:]) if neg else strip_parens(rhs)
    lit = re.fullmatch(r"0[xX][0-9A-Fa-f]+[uUlL]*|\d+[uUlL]*", body)
    if op == "=" and lit:
        v = int(re.sub(r"[uUlL]+$", "", body), 0)
        if v > 0xFFFFFFFF: return generic
        by = {}
        for k in range(8): by.setdefault((v >> (4 * k)) & 15, []).append(base + k)
        return f"{reg} = {body}: " + "; ".join(f"{pre} pin{'s' if len(p) > 1 else ''} {line_ranges(p)}: {nibble_text(n)}" for n, p in sorted(by.items(), key=lambda kv: kv[1][0]))
    if op in ("|=", "&=") and (op == "|=" or neg):
        items = [strip_parens(x) for x in split_top(body, "|")]
        found = [CR_PIN.fullmatch(x) for x in items]
        if all(found) and all(f.group(1) == reg[2] for f in found):
            pins = {}
            for f in found:
                kind, n, bit = f.group(2), int(f.group(3)), f.group(4)
                if not base <= n < base + 8: return generic
                what = (f"{kind} bits 11" if bit is None else f"{kind} bit {bit}") + (" (output, 50 MHz)" if kind == "MODE" and bit is None else " (output, 10 MHz)" if kind == "MODE" and bit == "0" else " (output, 2 MHz)" if kind == "MODE" else "")
                pins.setdefault(n, []).append(what)
            verb = "clears" if neg else "sets"
            return "; ".join(f"{pre}{n} {verb} " + " and ".join(w) for n, w in sorted(pins.items())) + "; the pin's final mode also depends on the other lines that touch it"
    return generic


RCC_REG = re.compile(r"(?:AHB\d?ENR\d?|APB\d?ENR\d?|APBENR\d|IOPENR|AHBENR)")
RCC_STMT = re.compile(r"(?<![\w.>])RCC\s*->\s*(\w+)\s*(<<=|>>=|[-+*/%&|^]?=)(?!=)\s*([^;]*);")
RCC_KIND = "RCC enable (the layer powers peripherals on itself)"
_gates = {}


def layer_gates():
    """Names X with a __HAL_RCC_<X>_CLK_ENABLE in the layer that does something or is a harmless stand-in for a block the layer has: the peripherals with a gate (fr_rcc_gate), the GPIO ports and AFIO."""
    if "g" not in _gates:
        def grab(fn, pat):
            try: return set(re.findall(pat, read_text(os.path.join(LAYER, fn))))
            except OSError: return set()
        ports = r"#define __HAL_RCC_((?:GPIO[A-K]|AFIO))_CLK_ENABLE\(\)"
        _gates["g"] = grab("stm32_hal_rcc_gen.h", r"#define __HAL_RCC_(\w+?)_CLK_ENABLE\(\)\s+fr_rcc_gate\(") | grab("stm32_hal_names.h", ports) | grab("stm32_hal_mspm0.h", ports)
    return _gates["g"]


def comment_start(s):
    k = min([i for i in (s.find("//"), s.find("/*")) if i >= 0] or [len(s)])
    return k


RCC_MACRO = re.compile(r"(?<![\w.>])(SET_BIT|CLEAR_BIT|MODIFY_REG|WRITE_REG|READ_BIT|CLEAR_REG)\s*\(\s*RCC\s*->\s*(\w+)\s*([,)])")
RCC_MACRO_WHY = {
    "CLEAR_BIT": "clock disable: the layer's disable macros do nothing for a GPIO port and count users for other gates, so a disable is not the same step as in ST",
    "CLEAR_REG": "clock disable: the layer's disable macros do nothing for a GPIO port and count users for other gates, so a disable is not the same step as in ST",
    "MODIFY_REG": "MODIFY_REG on a clock register clears and sets bits in one step; the layer's enable macros only set, so the clear half has no counterpart",
    "WRITE_REG": "WRITE_REG on a clock register writes every enable bit at once and clears the others; the layer's enable macros only set",
    "READ_BIT": "READ_BIT of a clock register reads a gate back (ST's own enable macros do it to wait one cycle); the layer has no gate to read",
}


def rcc_setbit_statements(s):
    """[(start, end, reg, rhs)] for each `SET_BIT(RCC->reg, bits);` statement on the line. Raises Fail(reason) for any other CMSIS macro on an RCC register."""
    found = []
    for m in RCC_MACRO.finditer(s):
        name, reg, sep = m.groups()
        if name != "SET_BIT": raise Fail(RCC_MACRO_WHY[name])
        if sep != ",": raise Fail("SET_BIT without a bit argument")
        close = find_close(s, s.index("(", m.start()))
        if close is None: raise Fail("SET_BIT statement runs over more than one line")
        tail = re.match(r"\s*;", s[close + 1:])
        if not tail: raise Fail("SET_BIT inside a larger expression")
        found.append((m.start(), close + 1 + tail.end(), reg, s[m.end():close].strip()))
    return found


def rewrite_rcc(s, kinds):
    """(new line, kinds rewritten, names rewritten) for `RCC->xxxENR |= RCC_xxxENR_<X>EN | ...;` or `SET_BIT(RCC->xxxENR, RCC_xxxENR_<X>EN | ...);` where every <X> has a clock gate in the layer. Raises Fail(reason)."""
    gates = layer_gates()
    cut = comment_start(s)
    out, pos, did = [], 0, set()
    stmts = [(m.start(), m.end(), *m.groups()) for m in RCC_STMT.finditer(s)]
    stmts += [(a, b, reg, "|=", rhs) for a, b, reg, rhs in rcc_setbit_statements(s[:cut])]
    for start, end, reg, op, rhs in sorted(stmts):
        if start >= cut: break
        if not RCC_REG.fullmatch(reg): raise Fail(f"RCC->{reg} is not a clock-enable register")
        if op == "&=": raise Fail("clock disable: the layer's disable macros do nothing for a GPIO port and count users for other gates, so a disable is not the same step as in ST")
        if op != "|=": raise Fail(f"RCC->{reg} written with {op}: not a plain set of enable bits")
        if re.search(r"/\*|//", rhs): raise Fail("comment inside the statement")
        names = []
        for part in split_top(rhs, "|"):
            fm = re.fullmatch(r"RCC_" + reg + r"_(\w+?)EN", strip_parens(part))
            if not fm: raise Fail(f"`{part.strip()[:40]}` is not an enable bit of RCC->{reg}")
            bit = fm.group(1); pm = re.fullmatch(r"IOP([A-K])", bit)
            names.append("GPIO" + pm.group(1) if pm else bit)
        bad = [n for n in names if n not in gates]
        if bad: raise Fail("no clock gate for " + ", ".join(bad) + " in the layer (the peripheral has no route here)")
        if not prefix_ok(s, start): raise Fail("clock enable inside a larger expression")
        calls = " ".join(f"__HAL_RCC_{n}_CLK_ENABLE();" for n in names)
        if len(names) > 1 and re.search(r"(\)|\belse|\bdo)\s*$", s[:start]): calls = "{ " + calls + " }"
        out += [s[pos:start], calls]; pos = end; did.add(RCC_KIND)
    out.append(s[pos:])
    new = "".join(out)
    if not did: raise Fail("no `RCC->xxxENR |= bits;` or `SET_BIT(RCC->xxxENR, bits);` statement on the line")
    left = [k for k in kinds if re.search(r"\b" + re.escape(k) + r"\b", new)]
    if left: raise Fail("the line also uses " + ", ".join(sorted(left)) + " outside a clock-enable statement")
    return new, did, set(kinds)


def rewrite(s, facts, kinds_at_line, top=True):
    """(new line text, kinds rewritten, register names rewritten). Raises Fail(reason) on the first access that has no certain rewrite."""
    out, pos, did, regs = [], 0, set(), set()
    for m in list(ACC.finditer(s)):
        if m.start() < pos: continue
        chain, reg = m.group(1).strip(), m.group(2)
        after = s[m.end():]
        if reg not in kinds_at_line: continue                          # the compiler accepted this one (or it is another type's field)
        kind = kinds_at_line[reg]
        prev = s[:m.start()].rstrip()
        if (prev.endswith("&") and not prev.endswith("&&") and not operand_before_amp(s, len(prev) - 1)) or (prev.endswith(("++", "--")) and not operand_before_amp(s, len(prev) - 2)):
            raise Fail("address taken or incremented: " + kind)
        regs.add(reg)
        comp = COMPOUND.match(after); plain = PLAIN_ASSIGN.match(after)
        if kind == "USART":                                             # DR
            if comp: raise Fail("compound access to the USART data register")
            new = "TDR" if plain else "RDR"
            out += [s[pos:m.start()], chain, s[m.start() + len(chain):m.end()].replace("DR", new)]
            pos = m.end(); did.add("USART DR"); continue
        if kind == "TIM":
            tim = re.fullmatch(r"(TIM\d+)", chain)
            hm = re.fullmatch(r"([A-Za-z_]\w*)\s*\.\s*Instance", chain); hp = re.fullmatch(r"([A-Za-z_]\w*)\s*->\s*Instance", chain)
            if tim:
                h = facts.handle(tim.group(1))
                if not h: raise Fail(facts.no_handle(tim.group(1)))
                handle = "&" + h
            elif hm: handle = "&" + hm.group(1)
            elif hp: handle = hp.group(1)
            else: raise Fail("timer reached through an expression, no handle named")
            ch = "TIM_CHANNEL_" + reg[3] if reg.startswith("CCR") else None
            if reg in TIM_FLAG or reg == "EGR":
                text, stop, d = tim_status(s, m, after, reg, handle, comp, plain, top)
                out += [s[pos:m.start()], text]; pos = stop; did.add(d); continue
            if comp: raise Fail("compound access to a timer register")
            if plain:
                if not top or not prefix_ok(s, m.start()): raise Fail("timer write inside a larger expression")
                end = stmt_end(s, m.end())
                if end is None: raise Fail("statement runs over more than one line")
                rhs = s[m.end() + plain.end():end].strip()
                if re.search(r"/\*|//", rhs): raise Fail("comment inside the statement")
                rhs, sub, subregs = rewrite(rhs, facts, kinds_at_line, top=False) if ACC.search(rhs) else (rhs, set(), set())
                regs |= subregs
                if reg[:3] not in ("CCR", "ARR", "CNT"): raise Fail("no macro that does the same thing for the timer register " + reg)
                call = {"CCR": f"__HAL_TIM_SET_COMPARE({handle}, {ch}, {rhs});", "ARR": f"__HAL_TIM_SET_AUTORELOAD({handle}, {rhs});", "CNT": f"__HAL_TIM_SET_COUNTER({handle}, {rhs});"}[reg[:3]]
                out += [s[pos:m.start()], call]; pos = end + 1; did |= {"TIM " + reg[:3]} | sub
            else:
                if reg[:3] not in ("CCR", "ARR", "CNT"): raise Fail("no macro that does the same thing for the timer register " + reg)
                call = {"CCR": f"__HAL_TIM_GET_COMPARE({handle}, {ch})", "ARR": f"__HAL_TIM_GET_AUTORELOAD({handle})", "CNT": f"__HAL_TIM_GET_COUNTER({handle})"}[reg[:3]]
                out += [s[pos:m.start()], call]; pos = m.end(); did.add("TIM " + reg[:3])
            continue
        if kind == "GPIO":
            port = chain
            if reg in ("CRL", "CRH"): raise Fail(decode_crx(s, m, chain, reg, comp, plain))
            if reg == "IDR":
                am = re.match(r"\s*&\s*([A-Za-z_]\w*|\([^()]*\))", after)
                if not am or not single_pin(am.group(1), facts): raise Fail("IDR read that does not test one named pin")
                q, nxt = s[:m.start()].rstrip(), s[m.end() + am.end():].lstrip()
                if not (q == "" or q[-1] in "(,;{}?:" or q.endswith(("&&", "||")) or re.search(r"\breturn$", q) or (q[-1] == "=" and q[-2:-1] not in ("=", "!", "<", ">"))): raise Fail("IDR read inside an expression the rewrite cannot place")
                if not (nxt[:1] in (")", ";", ",", "?", "}") or nxt.startswith(("&&", "||"))): raise Fail("IDR read followed by an operator that binds to the mask")
                pin = am.group(1).strip()
                out += [s[pos:m.start()], f"(HAL_GPIO_ReadPin({port}, {pin}) == GPIO_PIN_SET ? {pin} : 0U)"]; pos = m.end() + am.end(); did.add("GPIO IDR"); continue
            if not (plain or comp): raise Fail(f"{reg} read: the output latch has no HAL read")
            if not top or not prefix_ok(s, m.start()): raise Fail(f"{reg} write inside a larger expression")
            end = stmt_end(s, m.end())
            if end is None: raise Fail("statement runs over more than one line")
            op_len = (plain or comp).end(); op = (plain or comp).group(0).strip()
            rhs = s[m.end() + op_len:end].strip()
            if re.search(r"/\*|//", rhs) or ACC.search(rhs): raise Fail("comment or another register access inside the statement")
            call = None
            if reg == "BSRR":
                if op not in ("=", "|="): raise Fail("BSRR written with " + op)
                body = strip_parens(rhs)
                sh = re.fullmatch(r"(.+?)\s*<<\s*(?:16|0x10)[uUlL]*", body, re.S)
                if sh:
                    left = strip_parens(sh.group(1))
                    if re.search(r"<<|>>", left) or re.search(r"[|&^<>=?:,!]", re.sub(r"->|\(\s*\w+\s*\)", "", top_level(left))): raise Fail("BSRR reset mask is not one plain operand before `<< 16`")
                    call = f"HAL_GPIO_WritePin({port}, {mask_arg(left, facts)}, GPIO_PIN_RESET);"
                elif any(re.search(r"<<\s*(16|0x10)[uUlL]*\s*$", strip_parens(p)) for p in split_top(body, "|")) and len(split_top(body, "|")) > 1: raise Fail("BSRR sets and resets in one write")
                elif known16(body, facts): call = f"HAL_GPIO_WritePin({port}, {body}, GPIO_PIN_SET);"
                else: raise Fail(f"BSRR value `{body[:60]}` is not shown to be below 0x10000 (a GPIO_PIN_n or LL_GPIO_PIN_n constant, a label defined as one, a uint16_t or a literal), so it may also reset pins")
            elif reg == "BRR":
                if op not in ("=", "|="): raise Fail("BRR written with " + op)
                call = f"HAL_GPIO_WritePin({port}, {mask_arg(rhs, facts)}, GPIO_PIN_RESET);"
            elif reg == "ODR":
                if op == "|=": call = f"HAL_GPIO_WritePin({port}, {mask_arg(rhs, facts)}, GPIO_PIN_SET);"
                elif op == "^=": call = f"HAL_GPIO_TogglePin({port}, {mask_arg(rhs, facts)});"
                elif op == "&=":
                    if not rhs.startswith("~"): raise Fail("ODR &= with a mask that is not `~mask`")
                    operand = rhs[1:].strip()
                    t = re.sub(r"->|^\(\s*\w+\s*\)", "", top_level(operand))
                    if re.search(r"[|&^<>=?:,+\-*/%]", t) and not (operand.startswith("(") and find_close(operand, 0) == len(operand) - 1): raise Fail("ODR clear mask has an operator the rewrite cannot place after `~`")
                    call = f"HAL_GPIO_WritePin({port}, {mask_arg(operand, facts)}, GPIO_PIN_RESET);"
                else: raise Fail("ODR written with " + op + ": the whole port value has no single HAL call")
            else: raise Fail(f"{reg} access not covered")
            out += [s[pos:m.start()], call]; pos = end + 1; did.add("GPIO " + reg)
    out.append(s[pos:])
    return "".join(out), did, regs


def rewrite_null(body, cols):
    """(new line, kinds) with the NULL the compiler points at replaced by 0. Raises Fail(reason). Only a bare NULL or (NULL) that is a whole operand: followed by `,` `)` `;` `]` or `}`."""
    cols = sorted(set(cols), reverse=True)
    if not cols or 0 in cols: raise Fail("the compiler gave no column")
    for col in cols:
        i = col - 1
        m = re.match(r"\(\s*NULL\s*\)|NULL(?![\w])", body[i:])
        if not m: raise Fail("the compiler's column does not point at NULL")
        if body[i + m.end():].lstrip()[:1] not in (",", ")", ";", "]", "}", ""): raise Fail("NULL is part of a larger expression")
        body = body[:i] + "0" + body[i + m.end():]
    return body, {"NULL as an integer"}


DEFINE = re.compile(r"(\s*#\s*define\s+\w+(?:\([^)]*\))?[ \t]+)(.*)$", re.S)


def rewrite_define(body, facts, kinds):
    """(new line, kinds, regs) for a `#define NAME body` line whose body holds the register access: the rewrite of the body as a statement of its own. Raises Fail(reason)."""
    m = DEFINE.match(body)
    if not m: raise Fail("the access is inside a macro the rewrite cannot read")
    if body.rstrip().endswith("\\"): raise Fail("macro definition runs over more than one line")
    new, did, regs = rewrite(m.group(2), facts, kinds)
    return m.group(1) + new, {d + " (in a macro)" for d in did}, regs


def first_include(lines):
    """Index of the first `#include` line of a file (never one in a comment block), or None."""
    inc = False
    for k, l in enumerate(lines):
        t = l.strip()
        if inc:
            if "*/" in t: inc = False
            continue
        if t.startswith("/*") and "*/" not in t: inc = True; continue
        if re.match(r"#\s*include\b", t): return k
    return None


# ---------------------------------------------------------------- classification of what stays
GROUPS = [   # (group, reason, test(msg, line))
    ("The project's own bug", "NULL passed as an integer: the ST compiler (GCC 14) rejects it too; the replacement is 0 where the compiler's column points at NULL", lambda m, l: verdict.INT_NULL.search(m) is not None),
    ("C library names with no header", "the name's header is not included in the file; ST's toolchain pulls it in through other headers, TI's does not", lambda m, l: verdict.cause(m) == "libc"),
    ("ST USB and USB PD libraries", "the project includes the header, and ST's USB device, host and USB PD libraries are left out of the build on purpose (ST's SLA0044 licence limits them to ST devices)", lambda m, l: re.search(r"'(?:\w+/)*(?:usbd|usbh|usbpd)_\w+\.h' file not found", m) is not None),
    ("Missing headers", "the header is in no folder of the project's include list and the layer does not provide it: a library or vendor folder the repository does not carry", lambda m, l: "file not found" in m),
    ("Calls the layer does not have", "the layer has no body or stand-in for this call; a stand-in or a different peripheral is a decision", lambda m, l: "implicit declaration of function" in m),
    ("HRTIM", "the MSPM0 has no high-resolution timer; its registers have no counterpart", lambda m, l: re.search(r"HRTIM|hrtim", m + l) is not None),
    ("SDADC, DAC and other ADC types", "the chip has no such block (or not by that name)", lambda m, l: re.search(r"SDADC|DAC\d|HAL_DAC", m + l) is not None),
    ("RCC", "clock enable bits; the layer's __HAL_RCC_*_CLK_ENABLE macros do this, and which one depends on the peripheral", lambda m, l: re.search(r"\bRCC\s*->|RCC_", l) is not None),
    ("bxCAN", "bxCAN has no carried route; the MSPM0G parts have MCAN, a different block with different registers", lambda m, l: re.search(r"\bCAN\w*|CAN_", m + " " + l) is not None),
    ("GPIO output and input registers", "a set, clear, toggle or read idiom the rewrite could not show to be exact (see the detail)", lambda m, l: re.search(r"no member named '(BSRR|BRR|ODR|IDR)' in 'GPIO_Regs'", m) is not None),
    ("EXTI", "interrupt-line registers; the layer sets lines through HAL_GPIO_Init with a GPIO_MODE_IT_* mode, which line and edge is the program's decision", lambda m, l: "EXTI" in l),
    ("Flash", "flash programming registers; the MSPM0 flash has its own controller and different unlock and erase steps", lambda m, l: re.search(r"FLASH", l) is not None),
    ("LPTIM", "low-power timer registers; the layer's LPTIM calls are the way in", lambda m, l: "LPTIM" in l),
    ("Debug and system", "CoreDebug and watchdog registers", lambda m, l: re.search(r"CoreDebug|IWDG", l) is not None),
    ("GPIO pin configuration", "pin mode and type registers (CRL, CRH, MODER, OTYPER, ...) have no one-to-one field; HAL_GPIO_Init with the mode the line sets is the call, and the mode is the program's decision", lambda m, l: "GPIO_Regs" in m),
    ("SPI registers", "SPI status and data registers have no one-to-one field (REGISTERS.md); HAL_SPI_* is the way in", lambda m, l: "SPI_TypeDef" in m or "SPI_" in l),
    ("Timer registers", "timer status, control and compare-output registers (SR, CR1, CCER, DIER, BDTR, EGR, PSC) have no one-to-one field; the HAL_TIM_* calls set them", lambda m, l: "GPTIMER_Regs" in m or re.search(r"\bTIM\d+\b", l) is not None),
    ("UART registers", "control, baud-rate and status registers are split differently on the chip (REGISTERS.md); HAL_UART_Init or the LL_USART_* calls set them, and a status bit may have no equivalent", lambda m, l: "USART->" in m or "FR_NO_EQUIVALENT" in m or "USART" in l),
]


def classify(msgs, line):
    m = " ".join(msgs)
    for g, why, test in GROUPS:
        if test(m, line): return g, why
    return "Other", "no rewrite is certain for this line"


# ---------------------------------------------------------------- the entry points
def kind_of(msg, reg_hint=None):
    """(register name, kind) of a compiler error that names a field of a peripheral type, or None."""
    m = re.search(r"no member named '(\w+)' in '(\w+)'", msg)
    if m:
        reg, typ = m.groups()
        k = {"GPIO_Regs": "GPIO", "GPTIMER_Regs": "TIM"}.get(typ)
        return (reg, k) if k else None
    m = re.search(r"'(DR)' is unavailable: no equivalent register on this chip: USART->DR", msg)
    if m: return ("DR", "USART")
    m = re.search(r"use of undeclared identifier '(RCC_\w+)'", msg)
    if m: return (m.group(1), "RCC")
    return None


def explained(msg, old, new):
    """True when the error names a field the rewrite handles, or an undeclared name that the rewrite removed from the line."""
    if kind_of(msg) or verdict.INT_NULL.search(msg): return True
    m = re.search(r"use of undeclared identifier '(\w+)'", msg)
    return bool(m and re.search(r"\b" + m.group(1) + r"\b", old) and not re.search(r"\b" + m.group(1) + r"\b", new))


def suggest(errors, files, root=None):
    """Patches and the lines that need a person. errors: dicts with file, line, msg, abs (repeats of one header error are one line), col and macro where the check found them.
    root: the project folder (paths of a macro's definition are made relative to it)."""
    facts = Facts(files)
    by_line, macros, libc = {}, {}, {}
    if root is None:
        e0 = next((e for e in errors if e.get("abs") and e["abs"].endswith(e["file"]) and not os.path.isabs(e["file"])), None)
        root = e0["abs"][:len(e0["abs"]) - len(e0["file"])].rstrip(os.sep) if e0 else None
    for e in errors:
        if not e.get("line"): continue
        mc = e.get("macro")
        if kind_of(e["msg"]) and mc and root and mc["abs"].startswith(root + os.sep) and os.path.exists(mc["abs"]):      # the access is in a macro's definition: that line is the one to change
            r = macros.setdefault((mc["abs"], mc["line"]), {"file": os.path.relpath(mc["abs"], root), "msgs": [], "uses": []})
            r["msgs"].append(e["msg"]); r["uses"].append((e["file"], e["line"], e["abs"]))
            continue
        if verdict.cause(e["msg"]) == "libc" and not e.get("own_bug"):
            m = re.search(r"'(\w+)'", e["msg"])
            r = libc.setdefault(e["abs"], {"file": e["file"], "names": {}, "lines": set()})
            r["names"][m.group(1)] = verdict.LIBC_HEADERS[m.group(1)]; r["lines"].add(e["line"])
            continue
        r = by_line.setdefault((e["abs"], e["line"]), {"file": e["file"], "msgs": [], "cols": []})
        r["msgs"].append(e["msg"]); r["cols"].append(e.get("col", 0))
    patches, person, cache = [], [], {}

    def lines_of(ab):
        if ab not in cache:
            try: cache[ab] = split_lines(read_text(ab))
            except OSError: cache[ab] = []
        return cache[ab]

    for (ab, ln), rec in sorted(by_line.items(), key=lambda kv: (kv[1]["file"], kv[0][1])):
        lines = lines_of(ab)
        if not (0 < ln <= len(lines)):
            person.append({"file": rec["file"], "line": ln, "group": "Other", "reason": "no source line", "src": ""}); continue
        raw = lines[ln - 1]; body, eol = split_eol(raw)
        kinds = {}
        for msg in rec["msgs"]:
            k = kind_of(msg)
            if k: kinds[k[0]] = k[1]
        reason, new, did, regs = None, None, set(), set()
        nulls = [c for m, c in zip(rec["msgs"], rec["cols"]) if verdict.INT_NULL.search(m)]
        if nulls and not kinds:
            try: new, did = rewrite_null(body, nulls); regs = set()
            except Fail as f: reason = str(f)
        elif not kinds: reason = None
        else:
            try:
                if "RCC" in kinds.values():
                    if set(kinds.values()) != {"RCC"}: raise Fail("a clock line and a register access on one line")
                    new, did, regs = rewrite_rcc(body, kinds)
                else: new, did, regs = rewrite(body, facts, kinds)
            except Fail as f: reason = str(f)
        if new is not None and new != body:
            unexplained = [m for m in rec["msgs"] if not explained(m, body, new)]
            left = sorted(set(kinds) - regs)
            if unexplained: reason, new = "the line has other errors as well: " + unexplained[0][:70], None
            elif left: reason, new = "the line also touches " + ", ".join(left) + ", which has no rewrite", None
        if new is not None and new != body:
            patches.append({"file": rec["file"], "abs": ab, "line": ln, "old": body, "new": new, "eol": eol, "kind": ", ".join(sorted(did))})
        else:
            g, why = classify(rec["msgs"], body)
            person.append({"file": rec["file"], "line": ln, "group": g, "reason": why, "detail": reason or "", "src": body.strip()[:110]})
    for (mab, mln), rec in sorted(macros.items(), key=lambda kv: (kv[1]["file"], kv[0][1])):       # a register access in a macro: the #define line is rewritten once for all its uses
        lines = lines_of(mab)
        raw = lines[mln - 1] if 0 < mln <= len(lines) else ""
        body, eol = split_eol(raw)
        kinds = {}
        for msg in rec["msgs"]:
            k = kind_of(msg)
            if k: kinds[k[0]] = k[1]
        new = reason = None
        try:
            if "RCC" in kinds.values(): raise Fail("a clock line in a macro")
            new, did, regs = rewrite_define(body, facts, kinds)
            left = sorted(set(kinds) - regs)
            if left: new, reason = None, "the macro also touches " + ", ".join(left) + ", which has no rewrite"
        except Fail as f: reason = str(f)
        if new is not None and new != body:
            patches.append({"file": rec["file"], "abs": mab, "line": mln, "old": body, "new": new, "eol": eol, "kind": ", ".join(sorted(did)), "uses": len({(u[0], u[1]) for u in rec["uses"]})})
        else:
            g, why = classify(rec["msgs"], body)
            for f, l in sorted({(u[0], u[1]) for u in rec["uses"]}):
                person.append({"file": f, "line": l, "group": g, "reason": why, "detail": "inside the macro `" + body.strip()[:70] + "`: " + (reason or "no rewrite is certain"), "src": body.strip()[:110]})
    for ab, rec in sorted(libc.items(), key=lambda kv: kv[1]["file"]):                             # a C library name with no header: the include, before the file's first #include
        lines = lines_of(ab)
        k = first_include(lines)
        have = {h for h in rec["names"].values() if re.search(r"#\s*include\s*<" + re.escape(h) + ">", "".join(lines))}
        need = sorted(set(rec["names"].values()) - have)
        if k is None or not need:
            why = "the file has no #include line to put the header before" if k is None else "the header is already included, so the declaration is hidden by a condition the rewrite cannot read"
            for ln in sorted(rec["lines"]): person.append({"file": rec["file"], "line": ln, "group": "C library names with no header", "reason": "the name's header is not included in the file; ST's toolchain pulls it in through other headers, TI's does not", "detail": why, "src": ""})
            continue
        body, eol = split_eol(lines[k])
        new = "".join(f"#include <{h}>{eol or chr(10)}" for h in need) + body
        patches.append({"file": rec["file"], "abs": ab, "line": k + 1, "old": body, "new": new, "eol": eol, "kind": "C library include", "names": sorted(rec["names"]), "covers": sorted(rec["lines"])})
    return {"patches": patches, "person": person}


def apply_lines(patches):
    """{abs path: list of lines with the patched ones replaced}. A patch that adds a line (an #include) is split into lines, and the patches of one file go from the last line to the first so the numbers stay true."""
    new = {}
    for p in sorted(patches, key=lambda p: (p["abs"], -p["line"])):
        lines = new.setdefault(p["abs"], split_lines(read_text(p["abs"])))
        lines[p["line"] - 1:p["line"]] = split_lines(p["new"] + p["eol"])
    return new


def unified_diff(patches, root, context=3):
    """One unified diff for `patch -p1` from the project folder. Lines come back byte for byte (latin-1 text)."""
    out = []
    for ab, new in sorted(apply_lines(patches).items(), key=lambda kv: os.path.relpath(kv[0], root)):
        rel = os.path.relpath(ab, root).replace(os.sep, "/")
        old = split_lines(read_text(ab))
        for l in difflib.unified_diff(old, new, "a/" + rel, "b/" + rel, n=context, lineterm="\n"):
            out.append(l if l.endswith("\n") else l + "\n\\ No newline at end of file\n")
    return "".join(out)


def apply_copies(patches, root, outdir):
    """Write patched copies of the affected files to outdir/<path relative to the project>. Returns {original abs: copy abs}."""
    mapping = {}
    for ab, lines in apply_lines(patches).items():
        dst = os.path.join(outdir, os.path.relpath(ab, root))
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        with open(dst, "wb") as f: f.write("".join(lines).encode("latin-1"))
        mapping[ab] = dst
    return mapping


def person_groups(person):
    """[(group, reason, detail, [(file, [lines])])] in a stable order."""
    g = {}
    for p in person: g.setdefault((p["group"], p["reason"], p.get("detail", "")), {}).setdefault(p["file"], []).append(p["line"])
    return [(k[0], k[1], k[2], sorted(v.items())) for k, v in sorted(g.items())]


def line_ranges(lines):
    lines = sorted(set(lines)); out, k = [], 0
    while k < len(lines):
        j = k
        while j + 1 < len(lines) and lines[j + 1] == lines[j] + 1: j += 1
        out.append(str(lines[k]) if j == k else f"{lines[k]}-{lines[j]}"); k = j + 1
    return ", ".join(out)
