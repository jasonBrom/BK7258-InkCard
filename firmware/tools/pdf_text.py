"""Extract text from an unencrypted local PDF for the InkCard TF reader.

Optional dependency: pypdf. No OCR, page images, attachments or networking.
The source and any existing output are left untouched.
"""
import argparse
from pathlib import Path
import re
import sys
import unicodedata

MAX_PDF = 128 * 1024 * 1024
MAX_BYTES = 4 * 1024 * 1024
MAX_PAGES = 2048


def clean(text, join):
    text = unicodedata.normalize('NFC', text)
    text = re.sub(r'[\x00-\x08\x0b-\x1f\x7f-\x9f\ufeff]', '', text.replace('\r\n', '\n').replace('\r', '\n'))
    text = '\n'.join(line.rstrip() for line in text.split('\n')).strip()
    text = re.sub(r'\n{3,}', '\n\n', text)
    # Opt-in, conservative. Keep blank lines, paragraph indentation, headings
    # and sentence endings, rather than defacing verse or source code.
    if join:
        result = []
        prev = ''
        for line in text.split('\n'):
            if (prev and line and re.match(r'[\u3040-\u30ff\u3400-\u9fff]', line) and
                    not prev.lstrip().startswith('#') and
                    not re.match(r'^\s*第.{1,9}[章篇卷回部节]', prev) and
                    (prev.endswith(('，', '、')) or
                     len(prev) >= 16 and re.search(r'[\u3040-\u30ff\u3400-\u9fff]$', prev))):
                result[-1] += line
            else:
                result.append(line)
            prev = line
        text = '\n'.join(result)
    return text


def convert(source, output, *, first=1, last=None, join=False, labels=True):
    from pypdf import PdfReader

    if source.suffix.lower() != '.pdf' or not 0 < source.stat().st_size <= MAX_PDF:
        raise ValueError('请选择不超过 128 MiB 的非空 PDF。')
    if output.suffix.lower() not in ('.txt', '.md') or output.name.upper() in ('BOOK.TXT', 'NFC.TXT'):
        raise ValueError('请使用新的 .txt 或 .md 文件名，避开卡片的 BOOK.TXT 和 NFC.TXT。')
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'输出已存在，未覆盖 {output}')
    data = bytearray()
    skipped = []
    with source.open('rb') as stream:
        reader = PdfReader(stream)
        if reader.is_encrypted:
            raise ValueError('不支持加密 PDF。请使用有权阅读的无加密文字版。')
        total = len(reader.pages)
        if last is None:
            last = total
        if first < 1 or first > last or last > total:
            raise ValueError(f'页码范围无效，原书共 {total} 页。')
        if last - first >= MAX_PAGES:
            raise ValueError('一次最多提取 2048 页，请用 --first 和 --last 分卷。')
        for n in range(first, last + 1):
            text = clean(reader.pages[n - 1].extract_text() or '', join)
            if not text or not any(c.isalnum() for c in text):
                skipped.append(n)
                continue
            prefix = f'# PDF 第 {n} 页\n\n' if labels else ''
            block = (prefix + text + '\n\n').encode('utf-8')
            if len(data) + len(block) > MAX_BYTES:
                raise ValueError(f'正文到第 {n} 页已超过 4 MiB，请用 --first 和 --last 分卷。')
            data.extend(block)
    if not data:
        raise ValueError('所选页面没有可提取的文字。扫描件请先在电脑上完成 OCR。')
    # Exclusive create is intentional, including when the destination was
    # created by a second conversion while the first one was running.
    out = output.open('xb')
    try:
        with out:
            if out.write(data) != len(data):
                raise OSError('文件未完整写入。')
    except BaseException:
        output.unlink(missing_ok=True)
        raise
    return last - first + 1 - len(skipped), skipped, len(data)


def main():
    cli = argparse.ArgumentParser(description='将文字 PDF 提取为山岚电子书。仅在本机处理，不覆盖已有文件。')
    cli.add_argument('pdf', type=Path)
    cli.add_argument('-o', '--output', type=Path, help='默认在 PDF 旁生成同名 .md')
    cli.add_argument('--first', type=int, default=1, help='从第几页开始，按 PDF 顺序从 1 数起')
    cli.add_argument('--last', type=int, help='最后一页，包含该页')
    cli.add_argument('--join-cjk', action='store_true', help='尝试拼接被排版折断的中文行，诗歌和代码请勿使用')
    cli.add_argument('--no-labels', action='store_true', help='不加 PDF 页码标题')
    args = cli.parse_args()
    output = args.output or args.pdf.with_suffix('.md')
    try:
        count, skipped, size = convert(args.pdf, output, first=args.first, last=args.last,
                                       join=args.join_cjk, labels=not args.no_labels)
    except ImportError:
        cli.exit(1, '请先安装依赖 python -m pip install pypdf\n')
    except (ValueError, OSError) as exc:
        cli.exit(1, f'{exc}\n')
    except Exception as exc:
        cli.exit(1, f'无法提取，请核对 PDF 或改用文字版。错误类型 {type(exc).__name__}\n')
    print(f'已提取 {count} 页，UTF-8 共 {size} 字节，保存到 {output}')
    if skipped:
        start = '、'.join(map(str, skipped[:16])) + (' 等' if len(skipped) > 16 else '')
        print(f'有 {len(skipped)} 页未提取到文字，已跳过第 {start} 页。', file=sys.stderr)
    print('请核对分栏、表格和换行。复制新文件到 TF 卡 BOOKS 目录即可阅读。')


if __name__ == '__main__':
    main()
