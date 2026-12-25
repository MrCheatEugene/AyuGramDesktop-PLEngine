"""Generate the PLEngine scalar factories and matching Python type hints."""
from pathlib import Path
import re
import sys

SCALARS = {
    'int': ('int32', 'MTP_int({})', 'int'),
    'long': ('uint64', 'MTP_long({})', 'int'),
    'double': ('double', 'MTP_double({})', 'float'),
    'string': ('const std::string&', 'MTP_string({})', 'str'),
    'bytes': ('const py::bytes&', 'MTP_bytes(QByteArray::fromStdString({}.cast<std::string>()))', 'bytes'),
}


def generate(destination, schemas):
    bindings = []
    stubs = [Path(__file__).with_name('plengine.pyi.in').read_text(encoding='utf-8')]
    for result in ('InputPeer', 'User'):
        bindings.append(
            f'py::class_<MTP{result}>(m, "{result}")\n'
            f'    .def_property_readonly("type_id", [](const MTP{result} &value) {{ return value.type(); }})\n'
            f'    .def("to_bytes", [](const MTP{result} &value) {{\n'
            '        mtpBuffer buffer;\n'
            '        value.write(buffer);\n'
            '        return py::bytes(reinterpret_cast<const char*>(buffer.constData()), buffer.size() * sizeof(mtpPrime));\n'
            '    });')
        stubs.append(f'class {result}:\n    @property\n    def type_id(self) -> int: ...\n    def to_bytes(self) -> bytes: ...')

    for path in schemas:
        declarations = path.read_text(encoding='utf-8').split('---functions---')[0]
        for name, fields, result in re.findall(
                r'^(\w+)#[\da-f]+ (.*?)= (InputPeer|User);', declarations, re.MULTILINE):
            params, args, hints = [], [], []
            for field in fields.split():
                key, _, kind = field.partition(':')
                if kind not in SCALARS:
                    break
                cpp, convert, hint = SCALARS[kind]
                params.append(f'{cpp} {key}_')
                args.append(convert.format(key + '_'))
                hints.append(f'{key}: {hint}')
            else:
                factory = name[0].upper() + name[1:]
                bindings.append(
                    f'm.def("{factory}", []({", ".join(params)}) -> MTP{result} {{ '
                    f'return MTP{result}{{ MTP_{name}({", ".join(args)}) }}; }});')
                if hints:
                    hints.append('/')
                stubs.append(f'def {factory}({", ".join(hints)}) -> {result}: ...')

    (destination / 'scheme-pybind.inc').write_text('\n'.join(bindings) + '\n', encoding='utf-8')
    for name in ('ayu_tl.pyi', 'plengine.pyi'):
        (destination / name).write_text('\n\n'.join(stubs) + '\n', encoding='utf-8')


if __name__ == '__main__':
    generate(Path(sys.argv[1]), [Path(path) for path in sys.argv[2:]])
