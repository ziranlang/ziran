# Covers: stdlib.argparse.ArgumentDefaultsHelpFormatter stdlib.argparse.HelpFormatter stdlib.argparse.MetavarTypeHelpFormatter stdlib.argparse.RawDescriptionHelpFormatter stdlib.argparse.RawTextHelpFormatter
# Calls: stdlib.argparse.ArgumentDefaultsHelpFormatter.add_argument stdlib.argparse.ArgumentDefaultsHelpFormatter.add_arguments stdlib.argparse.ArgumentDefaultsHelpFormatter.add_text stdlib.argparse.ArgumentDefaultsHelpFormatter.add_usage stdlib.argparse.ArgumentDefaultsHelpFormatter.end_section stdlib.argparse.ArgumentDefaultsHelpFormatter.format_help stdlib.argparse.ArgumentDefaultsHelpFormatter.start_section stdlib.argparse.HelpFormatter.add_argument stdlib.argparse.HelpFormatter.add_arguments stdlib.argparse.HelpFormatter.add_text stdlib.argparse.HelpFormatter.add_usage stdlib.argparse.HelpFormatter.end_section stdlib.argparse.HelpFormatter.format_help stdlib.argparse.HelpFormatter.start_section stdlib.argparse.MetavarTypeHelpFormatter.add_argument stdlib.argparse.MetavarTypeHelpFormatter.add_arguments stdlib.argparse.MetavarTypeHelpFormatter.add_text stdlib.argparse.MetavarTypeHelpFormatter.add_usage stdlib.argparse.MetavarTypeHelpFormatter.end_section stdlib.argparse.MetavarTypeHelpFormatter.format_help stdlib.argparse.MetavarTypeHelpFormatter.start_section stdlib.argparse.RawDescriptionHelpFormatter.add_argument stdlib.argparse.RawDescriptionHelpFormatter.add_arguments stdlib.argparse.RawDescriptionHelpFormatter.add_text stdlib.argparse.RawDescriptionHelpFormatter.add_usage stdlib.argparse.RawDescriptionHelpFormatter.end_section stdlib.argparse.RawDescriptionHelpFormatter.format_help stdlib.argparse.RawDescriptionHelpFormatter.start_section stdlib.argparse.RawTextHelpFormatter.add_argument stdlib.argparse.RawTextHelpFormatter.add_arguments stdlib.argparse.RawTextHelpFormatter.add_text stdlib.argparse.RawTextHelpFormatter.add_usage stdlib.argparse.RawTextHelpFormatter.end_section stdlib.argparse.RawTextHelpFormatter.format_help stdlib.argparse.RawTextHelpFormatter.start_section
import argparse as ap

parser = ap.ArgumentParser(prog='build')
option = parser.add_argument('-n', '--number', type=int, default=5, help='line  one\nline two')
flag = parser.add_argument('--verbose', action='store_true', help='print details')
for cls in (ap.HelpFormatter, ap.ArgumentDefaultsHelpFormatter, ap.MetavarTypeHelpFormatter,
            ap.RawDescriptionHelpFormatter, ap.RawTextHelpFormatter):
    fmt = cls('build')
    fmt.add_usage(None, [option, flag], [], 'run: ')
    fmt.add_text('%(prog)s  input\n  file')
    fmt.start_section('Files')
    fmt.add_argument(option)
    fmt.start_section('Modes')
    fmt.add_arguments([option, flag])
    fmt.end_section()
    fmt.end_section()
    print(fmt.format_help())
