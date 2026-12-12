"""Bounded raster ingestion on Windows 11. Win98 only transfers original bytes."""
from pathlib import Path
import io
import uuid
import warnings

MAX_UPLOAD=8*1024*1024
MAX_PIXELS=16_000_000


def _prepare_image(raw, directory):
    from PIL import Image, ImageOps
    if not raw or len(raw)>MAX_UPLOAD:
        raise ValueError('Image : taille maximale 8 Mo / maximum image size: 8 MB.')
    Image.MAX_IMAGE_PIXELS=MAX_PIXELS
    with warnings.catch_warnings():
        warnings.simplefilter('error',Image.DecompressionBombWarning)
        with Image.open(io.BytesIO(raw)) as probe:
            if probe.format not in ('BMP','JPEG','PNG'):
                raise ValueError('Formats acceptes / supported formats: BMP, JPEG, PNG.')
            if getattr(probe,'n_frames',1)!=1 or probe.width*probe.height>MAX_PIXELS:
                raise ValueError('Image animee ou trop grande / animated or oversized image.')
            probe.verify()
        with Image.open(io.BytesIO(raw)) as source:
            image=ImageOps.exif_transpose(source)
            image.load()
            if image.mode in ('RGBA','LA') or 'transparency' in image.info:
                rgba=image.convert('RGBA'); flattened=Image.new('RGB',rgba.size,'white')
                flattened.paste(rgba,mask=rgba.getchannel('A')); image=flattened
            else: image=image.convert('RGB')
            directory=Path(directory); directory.mkdir(parents=True,exist_ok=True)
            path=directory/(uuid.uuid4().hex+'.png')
            try:
                image.save(path,format='PNG')
            except BaseException:
                path.unlink(missing_ok=True)
                raise
            return path


def prepare_image(raw,directory):
    try: return _prepare_image(raw,directory)
    except OSError as exc:
        raise ValueError('Image illisible ou endommagee / unreadable or damaged image.') from exc


def unpack_images(raw, name):
    """Return ordered (caption, image bytes) pairs, also accepting old drafts."""
    if not raw.startswith(b'RGI3'):
        return [(name,raw)]
    import struct
    parts=[]
    pos=4
    while pos<len(raw):
        if len(parts)>=4 or pos+8>len(raw):
            raise ValueError('Lot d images invalide.')
        namesize,size=struct.unpack_from('<II',raw,pos)
        pos+=8
        if not (0<namesize<260 and size and pos+namesize+size<=len(raw)):
            raise ValueError('Image tronquee.')
        caption=raw[pos:pos+namesize].decode('cp1252')
        pos+=namesize
        image=raw[pos:pos+size]
        if any(data==image for _,data in parts):
            raise ValueError('Cette image est deja jointe.')
        parts.append((caption,image))
        pos+=size
    if not parts:
        raise ValueError('Lot vide.')
    return parts
