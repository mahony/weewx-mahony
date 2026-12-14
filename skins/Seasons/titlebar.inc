## titlebar for weewx skins
## Copyright Tom Keffer, Matthew Wall
## See LICENSE.txt for your rights
#errorCatcher Echo
#encoding UTF-8

#set $show_rss = $to_bool($DisplayOptions.get('show_rss', True))
#set $show_reports = $to_bool($DisplayOptions.get('show_reports', True))

<div id="title_bar">
  <div id="title">
    <h1 class="page_title">$station.location</h1>
    <p class="lastupdate">$current.dateTime</p>
  </div>
#if $show_rss
  <div id="rss_link"><a href="rss.xml">RSS</a></div>
#end if
#if $show_reports
  <div id="reports">
    $gettext("Monthly Reports"):
    <select name="reports" onchange="openTabularFile(value)">
      #for $monthYear in $SummaryByMonth
      <option value="$monthYear">$monthYear</option>
      #end for
      <option selected>- $gettext("select month") -</option>
    </select>
    <br/>
    $gettext("Yearly Reports"):
    <select name="reports" onchange="openTabularFile(value)">
      #for $yr in $SummaryByYear
      <option value="$yr">$yr</option>
      #end for
      <option selected>- $gettext("select year") -</option>
    </select>
    <br/>
  </div>
#end if
</div>

## Reload button, shown only when the site runs as a home screen web app, which has
## no browser reload control of its own.
<style>
  button#app_reload { right: 16px; bottom: calc(16px + env(safe-area-inset-bottom, 0px));
                      width: 44px; height: 44px; font-size: 24px; line-height: 44px; }
  /* Keep clear of the rounded screen corner on tall iPhones. */
  @media (orientation: portrait) {
    button#app_reload { right: 56px; bottom: calc(64px + env(safe-area-inset-bottom, 0px));
                        width: 64px; height: 64px; font-size: 36px; line-height: 64px; }
  }
</style>
<button type="button" id="app_reload" aria-label="Reload page" hidden
        style="position:fixed; z-index:1000; padding:0; border:0; border-radius:50%;
               background:rgba(0,0,0,0.6); color:#fff;">&#x21bb;</button>
<script>
  (function () {
    var button = document.getElementById('app_reload');
    if (window.navigator.standalone || window.matchMedia('(display-mode: standalone)').matches) {
      button.hidden = false;
      button.addEventListener('click', function () { location.reload(); });
    }
  })();
</script>
