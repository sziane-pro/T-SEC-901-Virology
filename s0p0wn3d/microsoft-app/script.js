// Les boutons du bandeau cookies ferment le bandeau cookies
document.querySelectorAll('#cookie-bar .cookie-btns button').forEach(function (btn) {
  btn.addEventListener('click', function () {
    document.getElementById('cookie-bar').style.display = 'none';
  });
});

// « Non, merci » ferme le bandeau promo
document.getElementById('promo-dismiss').addEventListener('click', function (e) {
  e.preventDefault();
  document.getElementById('promo-bar').style.display = 'none';
});

// Accordéons : déplier / replier au clic
document.querySelectorAll('.accordion').forEach(function (head) {
  var panel = head.nextElementSibling;
  if (!panel || !panel.classList.contains('accordion-panel')) return;
  head.addEventListener('click', function () {
    head.classList.toggle('open');
    panel.classList.toggle('open');
  });
});
