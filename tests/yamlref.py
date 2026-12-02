"""PyYAML with UIXL's hook tags (!before, !wrap, ...): an independent reader the tests compare the C++
YAML reader with."""
import copy
import math

import yaml

TAGS = ("before", "after", "wrap", "replace", "add", "set", "filter")


class Op:
    """A tagged value: !before, !wrap, ..."""

    def __init__(self, op: str, value):
        self.op, self.value = op, value


class Loader(yaml.SafeLoader):
    def flatten_mapping(self, node):
        """Merge keys as the YAML spec says: own keys first, then the merged mappings, an earlier one before a later
        one. Some PyYAML builds let a later mapping of a merge list win when the mapping is nested."""
        own, merged = [], []
        for key, value in node.value:
            if key.tag != "tag:yaml.org,2002:merge":
                own.append((key, value))
                continue
            sources = value.value if isinstance(value, yaml.SequenceNode) else [value]
            for src in sources:
                if not isinstance(src, yaml.MappingNode):
                    raise yaml.constructor.ConstructorError("while constructing a mapping", node.start_mark,
                                                            "expected a mapping for merging", src.start_mark)
                self.flatten_mapping(src)
                merged.append(src.value)
        key_of = lambda key: (key.tag, key.value) if isinstance(key, yaml.ScalarNode) else id(key)
        seen, out = {key_of(k) for k, _ in own}, []
        for pairs in merged:
            for key, value in pairs:
                k = key_of(key)
                if k in seen:
                    continue
                seen.add(k)
                out.append((key, value))
        node.value = out + own


def _make(op):
    def construct(loader, node):
        if isinstance(node, yaml.SequenceNode):
            return Op(op, loader.construct_sequence(node, deep=True))
        if isinstance(node, yaml.MappingNode):
            return Op(op, loader.construct_mapping(node, deep=True))
        return Op(op, loader.construct_scalar(node) if node.value != "" else None)
    return construct


for _t in TAGS:
    Loader.add_constructor("!" + _t, _make(_t))


def load_all(stream) -> list:
    # an alias is the same object in PyYAML; every document is copied, as the C++ reader copies
    return [copy.deepcopy(d) for d in yaml.load_all(stream, Loader=Loader) if d]


def plain(v):
    """JSON-like: an operation as {"!op": value}, as uixl-cli yaml prints it."""
    if isinstance(v, Op):
        return {"!" + v.op: plain(v.value)}
    if isinstance(v, dict):
        return {str(k): plain(x) for k, x in v.items()}
    if isinstance(v, list):
        return [plain(x) for x in v]
    if isinstance(v, float) and math.isnan(v):
        return "nan"
    return v
