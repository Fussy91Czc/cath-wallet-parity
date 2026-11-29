"""Import the published Biblia Catholica edition for offline use in CATH Wallet."""
import argparse
import hashlib
import io
import json
import re
from pathlib import Path
from zipfile import ZipFile

VERSION = "0.4.0"


def paragraphs(text):
    return [{"text": paragraph.strip()} for paragraph in text.strip().split("\n\n") if paragraph.strip()]


def single_page(key, title, rows, image="", caption=""):
    return {"key": key, "title": title, "part": "", "chapters": [
        {"title": title, "rows": rows, "image": image, "caption": caption}
    ]}


def convert(archive, lang, output):
    stem = f"kniha/Biblia-Catholica-{VERSION}-{lang}"
    source = archive.read(f"{stem}-wallet-{lang}.json")
    assert source == archive.read(f"zdroj/{lang}.json")
    data = json.loads(source)
    assert data["version"] == VERSION and data["language"] == lang
    manuscript = archive.read(f"zdroj/Rukopis-{lang.upper()}.md").decode()
    introduction, rest = manuscript.split("\n---\n", 1)[1].split("\n# ", 1)
    front, body = rest.split("\n# ", 1)
    heading, preface = front.split("\n", 1)
    glossary_title = re.findall(r"^# (.+)$", manuscript, re.M)[-2]
    notes_title, notes = body.rsplit("\n# ", 1)[-1].split("\n", 1)
    notes = re.sub(r"\[([^\]]+)\]\((https?://[^)]+)\)", r"\1 · \2", notes)
    captions = re.findall(r"^!\[(.*?)\]\(art/ilustrace-[12]\.jpg\)$", manuscript, re.M)
    assert len(captions) == 2
    with ZipFile(io.BytesIO(archive.read(f"{stem}.epub"))) as epub:
        for name in [f"obalka-{lang}.jpg", "file0.jpg", "file1.jpg"]:
            target = output / name
            image = epub.read("EPUB/media/" + name)
            if target.exists():
                assert target.read_bytes() == image
            else:
                target.write_bytes(image)
        for i, caption in enumerate(captions):
            pages = [epub.read(n).decode() for n in epub.namelist() if n.endswith(".xhtml")]
            assert any(f"file{i}.jpg" in page and caption in page for page in pages)
    sections = [single_page("preface", heading.split(" {")[0],
                            paragraphs(introduction) + paragraphs(preface),
                            f"obalka-{lang}.jpg", data["title"])]
    ids = []
    chapter_count = 0
    for part_index, part in enumerate(data["parts"]):
        for book_index, book in enumerate(part["books"]):
            section = {"key": book["id"], "title": book["title"], "part": part["title"], "chapters": []}
            for chapter_index, chapter in enumerate(book["chapters"]):
                chapter_count += 1
                assert chapter["number"] == chapter_index + 1
                rows = []
                for verse in chapter["verses"]:
                    assert verse["id"] == "CATH.%s.%03d.%03d" % (book["id"], chapter["number"], verse["number"])
                    assert verse["text"] and f'#{verse["id"]}' in manuscript
                    ids.append(verse["id"])
                    rows.append({"id": verse["id"], "number": verse["number"], "text": verse["text"]})
                entry = {"title": chapter["title"], "number": chapter["number"], "rows": rows}
                if book_index == 0 and chapter_index == 0:
                    entry.update(image=f"file{part_index}.jpg", caption=captions[part_index])
                section["chapters"].append(entry)
            sections.append(section)
    assert (len(sections)-1, chapter_count, len(set(ids)), len(ids)) == (73, 277, 1367, 1367)
    sections += [single_page("glossary", glossary_title,
                             [{"term": term, "text": text} for term, text in data["glossary"].items()]),
                 single_page("notes", notes_title, paragraphs(notes))]
    edition = {key: data[key] for key in ("title", "subtitle", "author", "version", "language")}
    edition["sections"] = sections
    (output / f"{lang}.json").write_text(json.dumps(edition, ensure_ascii=False, separators=(",", ":")), encoding="utf-8")
    return ids


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with ZipFile(args.archive) as archive:
        for line in archive.read("SHA256SUMS.txt").decode().splitlines():
            digest, filename = line.split("  ", 1)
            assert hashlib.sha256(archive.read(filename)).hexdigest() == digest, filename
        orders = [convert(archive, lang, args.output) for lang in ("cs", "en", "de")]
        assert orders[0] == orders[1] == orders[2]
        print(f"{len(orders[0])} verse IDs and texts imported per language (cs/en/de)")
