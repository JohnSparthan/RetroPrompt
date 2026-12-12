"""Operations performed while the relay owns its database lock."""
from itertools import islice
from storage import ansi, MAX_CHATS

LANGUAGES = dict(fr='français', en='anglais', de='allemand', es='espagnol',
                 it='italien', pt='portugais')


def matches(store, scope, query):
    if scope in ('archive', 'trash'):
        state = 2 if scope == 'archive' else 1
        for ident, title in store.db.execute(
                'SELECT id,title FROM chats WHERE deleted=? ORDER BY updated DESC,id', (state,)):
            yield ident, 0, title
        return
    if scope not in ('search','chats') or not query.strip():
        raise ValueError('Saisir le texte recherche.')
    needle = query.lower()
    for ident, title in store.listing():
        if needle in title.lower():
            yield ident, 0, title
            if scope=='chats': continue
        for page, parts in enumerate(store.page_parts(ident)):
            for role, data in parts:
                value = data.decode('cp1252', 'replace')
                at = value.lower().find(needle)
                if at >= 0:
                    excerpt = ' '.join(value[max(0,at-20):at+70].split())
                    yield ident, page, f'{title} - p.{page+1} - {excerpt}'
                    break
            else:
                continue
            if scope=='chats': break


def result_page(store, request):
    scope, offset, query = request.split('\n', 2)
    offset = int(offset)
    if not 0 <= offset <= 2**30:
        raise ValueError('Page invalide.')
    from local_tools import occurrence,file_menu
    if scope.startswith('hits:'): return occurrence(store,scope[5:],query,offset)
    if scope.startswith('files:'): return file_menu(store,scope[6:],offset)
    rows = list(islice(matches(store,scope,query),offset,offset+41))
    return (str(int(len(rows)>40))+'\n'+ '\n'.join(
        f'{ident}\t{page}\t{title}' for ident,page,title in rows[:40])).encode('cp1252','replace')


def restore(store, ident):
    if len(store.listing()) >= MAX_CHATS:
        raise ValueError('Limite de conversations actives atteinte.')
    with store.db:
        if store.db.execute('UPDATE chats SET deleted=0 WHERE id=? AND deleted IN (1,2)',(ident,)).rowcount != 1:
            raise ValueError('Conversation introuvable.')
        store.select(ident)


def tool_request(store, chat, argument):
    kind, language, selection = argument.split('\n', 2)
    if language not in LANGUAGES or kind not in ('summary','translation','selection'):
        raise ValueError('Outil ou langue invalide.')
    if kind == 'selection':
        source = selection
    else:
        pieces = []
        size = 0
        for piece in store.chunks(chat['id']):
            size += len(piece)
            if kind == 'summary' and size > 200000:
                raise ValueError('Conversation trop longue. Utiliser une selection.')
            pieces.append(piece)
        source = b''.join(pieces).decode('cp1252','replace')
    if not source.strip():
        raise ValueError('Aucun texte a traiter.')
    label = 'Synthese' if kind == 'summary' else 'Traduction'
    instruction = ('Résume pour reprendre cette conversation, en moins de 8000 caractères'
                   if kind=='summary' else 'Traduis intégralement le texte suivant')
    prefix = f'{instruction} en {LANGUAGES[language]}.'
    if kind == 'summary':
        return label, prefix + '\n\n' + source
    parts = []
    pos = 0
    while pos < len(source):
        end = min(pos + 4000, len(source))
        if end < len(source):
            for separator in ('\n', ' '):
                split = source.rfind(separator, pos + 2000, end)
                if split >= 0:
                    end = split + 1
                    break
        parts.append(source[pos:end])
        pos = end
    return label, [f'{prefix} Partie {i}/{len(parts)}. Traduis uniquement cet extrait.\n\n{part}'
                   for i, part in enumerate(parts, 1)]
