"""Optional test. python -m pip install pypdf reportlab"""
from pathlib import Path
from tempfile import TemporaryDirectory
import sys
import unittest
from unittest.mock import patch

from pypdf import PdfWriter
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.cidfonts import UnicodeCIDFont
from reportlab.pdfgen import canvas

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import pdf_text


def fixture(path):
    pdfmetrics.registerFont(UnicodeCIDFont('STSong-Light'))
    f = canvas.Canvas(str(path), pagesize=(360, 260), invariant=1)
    for i, title in enumerate(('林间小路', None, '溪上听风'), start=1):
        if title is None:
            # Pure vector art, without a text layer.
            f.setFillColorRGB(0.1, 0.23, 0.16)
            f.circle(180, 130, 88, fill=1)
        else:
            f.setTitle('InkCard | Text extraction test')
            f.setFillColorRGB(0.1, 0.23, 0.16)
            f.setFont('Helvetica-Bold', 10)
            f.drawString(28, 223, 'INKCARD    /    TRAIL NOTES     %02d' % i)
            f.setFont('STSong-Light', 25)
            f.drawString(28, 171, title)
            f.setLineWidth(0.6)
            f.line(28, 154, 332, 154)
            f.setFont('STSong-Light', 13)
            f.drawString(28, 122, '风从山谷深处吹来，')
            f.drawString(28, 100, '带着湿润的草木香。')
        f.showPage()
    f.save()


class TextTest(unittest.TestCase):
    def test_book(self):
        with TemporaryDirectory() as td:
            d = Path(td)
            source = d/'walk.pdf'
            fixture(source)
            saved = source.read_bytes()
            book = d/'walk.md'
            count, blank, length = pdf_text.convert(source, book, join=True)
            self.assertEqual((count, blank, length), (2, [2], book.stat().st_size))
            text = book.read_text('utf-8')
            self.assertIn('# PDF 第 1 页', text)
            self.assertIn('# PDF 第 3 页', text)
            self.assertIn('林间小路\n风从', text)
            self.assertIn('吹来，带着湿润', text)
            with self.assertRaises(FileExistsError):
                pdf_text.convert(source, book)
            self.assertEqual(text, book.read_text('utf-8'))
            self.assertEqual(saved, source.read_bytes())
            part = d/'last.txt'
            pdf_text.convert(source, part, first=3, last=3, labels=False)
            self.assertIn('溪上听风', part.read_text('utf-8'))
            self.assertNotIn('# PDF', part.read_text('utf-8'))
            self.assertNotIn('林间小路', part.read_text('utf-8'))
            for low, high in [(0, 1), (1, 4), (2, 2), (3, 1)]:
                with self.assertRaises(ValueError):
                    pdf_text.convert(source, d/'empty.txt', first=low, last=high)
                self.assertFalse((d/'empty.txt').exists())
            for f in ['book.txt', 'NFC.TXT', 'renamed.epub']:
                with self.assertRaises(ValueError):
                    pdf_text.convert(source, d/f)
            with patch.object(pdf_text, 'MAX_BYTES', 5):
                with self.assertRaises(ValueError):
                    pdf_text.convert(source, d/'over.md')
                self.assertFalse((d/'over.md').exists())

    def test_reflow(self):
        passage = '第一章 从老城出发翻过门前的那座山\r\n岸边的柳树'
        self.assertEqual(pdf_text.clean(passage, True), passage.replace('\r', ''))
        a = '沿着石阶缓缓往上走就能看见前面的山'
        b = '坡上有几间老屋。'
        self.assertEqual(pdf_text.clean(a+'\n'+b, True), a+b)
        self.assertEqual(pdf_text.clean(a+'\n\n'+b, True), a+'\n\n'+b)

    def test_protected(self):
        with TemporaryDirectory() as td:
            source = Path(td)/'locked.pdf'
            with PdfWriter() as writer:
                writer.add_blank_page(width=180, height=180)
                writer.encrypt('test')
                with source.open('wb') as stream:
                    writer.write(stream)
            with self.assertRaisesRegex(ValueError, '加密'):
                pdf_text.convert(source, source.with_suffix('.md'))


if __name__ == '__main__':
    unittest.main()
