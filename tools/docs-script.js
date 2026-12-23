// SPDX-License-Identifier: MPL-2.0

(() => {
    const byId = id => document.getElementById(id);

    const pages = Array.from(document.querySelectorAll('#pages > article'));
    const navigationLinks = Array.from(document.querySelectorAll('#navigation a'));

    const searchInput = byId('search');
    const sidebar = byId('sidebar');
    const menuButton = byId('menu-button');

    const pageContainer = byId('pages');
    const searchResults = byId('search-results');
    const pageFooter = byId('page-footer');
    const tableOfContents = byId('toc');

    const originalTitle = 'Kivren Core · Documentation';

    function wrapTables() {
        document.querySelectorAll('article table').forEach(table => {
            const wrapper = document.createElement('div');

            wrapper.className = 'table-wrap';
            table.before(wrapper);
            wrapper.append(table);
        });
    }

    function closeMenu() {
        sidebar.classList.remove('open');
        menuButton.setAttribute('aria-expanded', 'false');
    }

    function toggleMenu() {
        const open = sidebar.classList.toggle('open');

        menuButton.setAttribute('aria-expanded', String(open));
    }

    function setSearchMode(active) {
        pageContainer.hidden = active;
        pageFooter.hidden = active;
        tableOfContents.hidden = active;
        searchResults.hidden = !active;
    }

    function updateNavigation(activePage) {
        for (const link of navigationLinks) {
            if (activePage && link.hash === '#' + activePage.id) {
                link.setAttribute('aria-current', 'page');
            } else {
                link.removeAttribute('aria-current');
            }
        }
    }

    function setPageLink(link, page, prefix, suffix) {
        link.hidden = !page;

        if (!page) {
            return;
        }

        link.href = '#' + page.id;
        link.textContent = prefix + page.dataset.title + suffix;
    }

    function updatePageFooter(page) {
        const index = pages.indexOf(page);

        byId('source-link').href = page.dataset.source;

        setPageLink(byId('previous-page'), pages[index - 1], '← ', '');
        setPageLink(byId('next-page'), pages[index + 1], '', ' →');
    }

    function updateTableOfContents(page) {
        const links = byId('toc-links');
        const headings = page.querySelectorAll('h2, h3');

        links.replaceChildren();

        for (const heading of headings) {
            const link = document.createElement('a');

            link.href = '#' + heading.id;
            link.textContent = heading.textContent;
            link.className = heading.tagName === 'H3' ? 'level-3' : '';

            links.append(link);
        }
    }

    function scrollToPage(target, page) {
        if (target && target !== page) {
            target.scrollIntoView();
        } else {
            window.scrollTo(0, 0);
        }
    }

    function showPage(scroll = true) {
        const hash = location.hash.slice(1);
        const target = byId(hash);
        const page = target?.closest('article') || pages[0];

        for (const item of pages) {
            item.hidden = item !== page;
        }

        setSearchMode(false);
        updateNavigation(page);

        byId('breadcrumb').textContent = page.dataset.title;
        document.title = page.dataset.title + ' · Kivren Core';

        updatePageFooter(page);
        updateTableOfContents(page);

        if (scroll) {
            scrollToPage(target, page);
        }
    }

    function findMatchingPages(terms) {
        const results = [];

        for (const page of pages) {
            const content = page.textContent.replace(/\s+/g, ' ').trim();
            const title = page.dataset.title.toLowerCase();
            const body = content.toLowerCase();

            if (!terms.every(term => body.includes(term))) {
                continue;
            }

            const position = body.indexOf(terms[0]);
            const start = Math.max(0, position - 55);
            const end = start + 210;

            const prefix = start ? '…' : '';
            const suffix = content.length > end ? '…' : '';
            const snippet = prefix + content.slice(start, end) + suffix;

            const score = terms.reduce((total, term) => {
                return total + (title.includes(term) ? 5 : 1);
            }, 0);

            results.push({ page, score, snippet });
        }

        return results.sort((first, second) => second.score - first.score);
    }

    function createSearchResult(result) {
        const link = document.createElement('a');

        link.className = 'result';
        link.href = '#' + result.page.id;

        const title = document.createElement('strong');
        title.textContent = result.page.dataset.title;

        const description = document.createElement('p');
        description.textContent = result.snippet;

        link.append(title, description);

        return link;
    }

    function updateSearchResults(results) {
        const count = byId('result-count');
        const list = byId('result-list');

        if (results.length) {
            const label = results.length === 1 ? ' matching page' : ' matching pages';

            count.textContent = results.length + label;
        } else {
            count.textContent = 'No matching pages. Try a different query.';
        }

        list.replaceChildren();

        for (const result of results) {
            list.append(createSearchResult(result));
        }
    }

    function handleSearch() {
        const query = searchInput.value.trim();

        if (!query) {
            showPage();
            return;
        }

        const terms = query.toLowerCase().split(/\s+/);
        const results = findMatchingPages(terms);

        setSearchMode(true);
        updateNavigation(null);

        byId('breadcrumb').textContent = 'Search';
        document.title = 'Search · ' + originalTitle;

        updateSearchResults(results);
        window.scrollTo(0, 0);
    }

    function handleHashChange() {
        searchInput.value = '';

        closeMenu();
        showPage();
    }

    function handleLinkClick(event) {
        const link = event.target.closest('a[href^="#doc-"]');

        if (!link) {
            return;
        }

        searchInput.value = '';
        closeMenu();

        if (link.hash === location.hash) {
            showPage();
        }
    }

    function handleKeyDown(event) {
        const activeTag = document.activeElement.tagName;

        if (event.key === '/' && !['INPUT', 'TEXTAREA'].includes(activeTag)) {
            event.preventDefault();
            searchInput.focus();
        }

        if (event.key === 'Escape') {
            searchInput.value = '';
            searchInput.blur();

            closeMenu();
            showPage();
        }
    }

    function initialize() {
        wrapTables();

        searchInput.addEventListener('focus', closeMenu);
        searchInput.addEventListener('input', handleSearch);
        window.addEventListener('hashchange', handleHashChange);
        document.addEventListener('click', handleLinkClick);
        document.addEventListener('keydown', handleKeyDown);
        menuButton.addEventListener('click', toggleMenu);

        showPage();
    }

    initialize();
})();
