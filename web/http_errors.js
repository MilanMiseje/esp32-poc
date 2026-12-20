function httpError(status) {
    console.error('HTTP', status);
    const messages = {
        400: 'neplatná požiadavka.',
        401: 'vyžaduje sa prihlásenie.',
        403: 'prístup bol odmietnutý.',
        404: 'požadovaná stránka alebo funkcia neexistuje.',
        405: 'požiadavka nie je povolená.',
        408: 'čas na odpoveď vypršal.',
        413: 'požiadavka je príliš veľká.',
        429: 'príliš veľa požiadaviek.',
        500: 'vnútorná chyba zariadenia.',
        503: 'zariadenie je dočasne nedostupné.',
    };
    return messages[status] || 'zariadenie vrátilo chybu.';
}
