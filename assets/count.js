// One visit count for the public website and its browser demo, with
// GoatCounter (https://www.goatcounter.com, open source, no cookies).
//
// It sends the page's path and title, the site the visitor came from, and the
// screen size, as one request. Nothing is stored in the browser, and nothing
// else is sent. It counts only on the public site: a local build, a preview or
// a test run sends nothing. The plugin's own launch headcount is a separate
// GoatCounter site, so web visits never mix with installs. The site code is
// public, the same way the plugin's is.
(function () {
  if (location.hostname !== 'thomas4f.github.io') return;
  var u = 'https://mxbmrp3-web.goatcounter.com/count'
    + '?p=' + encodeURIComponent(location.pathname)
    + '&t=' + encodeURIComponent(document.title)
    + '&s=' + encodeURIComponent(screen.width + ',' + screen.height + ',' + (window.devicePixelRatio || 1));
  if (document.referrer) u += '&r=' + encodeURIComponent(document.referrer);
  if (navigator.webdriver) u += '&b=153';  // a headless browser: GoatCounter's own bot mark
  new Image().src = u + '&rnd=' + Math.random().toString(36).slice(2);
})();
