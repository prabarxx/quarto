// Copyright (C) 2019  Joseph Artsimovich <joseph.artsimovich@gmail.com>, 4lex4 <4lex49@zoho.com>
// Use of this source code is governed by the GNU GPLv3 license that can be found in the LICENSE file.

#include <Dpi.h>
#include <ImageId.h>
#include <ImageTransformation.h>
#include <Margins.h>
#include <PageId.h>
#include <filters/page_layout/Alignment.h>
#include <filters/page_layout/Params.h>
#include <filters/page_layout/Settings.h>
#include <filters/page_layout/Utils.h>

#include <QDomDocument>
#include <QDomElement>
#include <QPolygonF>
#include <QRectF>
#include <QSizeF>
#include <boost/test/unit_test.hpp>

BOOST_AUTO_TEST_SUITE(CoreMarginsTestSuite)

BOOST_AUTO_TEST_CASE(test_default_constructor) {
  const Margins m;
  BOOST_CHECK(m.left() == 0.0);
  BOOST_CHECK(m.top() == 0.0);
  BOOST_CHECK(m.right() == 0.0);
  BOOST_CHECK(m.bottom() == 0.0);
}

BOOST_AUTO_TEST_CASE(test_value_constructor) {
  const Margins m(1.0, 2.0, 3.0, 4.0);
  BOOST_CHECK(m.left() == 1.0);
  BOOST_CHECK(m.top() == 2.0);
  BOOST_CHECK(m.right() == 3.0);
  BOOST_CHECK(m.bottom() == 4.0);
}

BOOST_AUTO_TEST_CASE(test_setters) {
  Margins m;
  m.setLeft(10.0);
  m.setTop(20.0);
  m.setRight(30.0);
  m.setBottom(40.0);
  BOOST_CHECK(m.left() == 10.0);
  BOOST_CHECK(m.top() == 20.0);
  BOOST_CHECK(m.right() == 30.0);
  BOOST_CHECK(m.bottom() == 40.0);
}

BOOST_AUTO_TEST_CASE(test_xml_roundtrip) {
  const Margins original(1.5, 2.5, 3.5, 4.5);
  QDomDocument doc;
  QDomElement el = original.toXml(doc, "margins");
  doc.appendChild(el);

  const QDomElement readEl = doc.documentElement();
  const Margins fromXml(readEl);
  BOOST_CHECK_CLOSE(fromXml.left(), original.left(), 0.01);
  BOOST_CHECK_CLOSE(fromXml.top(), original.top(), 0.01);
  BOOST_CHECK_CLOSE(fromXml.right(), original.right(), 0.01);
  BOOST_CHECK_CLOSE(fromXml.bottom(), original.bottom(), 0.01);
}

BOOST_AUTO_TEST_CASE(test_from_xml_attributes) {
  QDomDocument doc;
  QDomElement el = doc.createElement("margins");
  el.setAttribute("left", "1.0");
  el.setAttribute("top", "2.0");
  el.setAttribute("right", "3.0");
  el.setAttribute("bottom", "4.0");
  const Margins m(el);
  BOOST_CHECK_CLOSE(m.left(), 1.0, 0.01);
  BOOST_CHECK_CLOSE(m.top(), 2.0, 0.01);
  BOOST_CHECK_CLOSE(m.right(), 3.0, 0.01);
  BOOST_CHECK_CLOSE(m.bottom(), 4.0, 0.01);
}

BOOST_AUTO_TEST_SUITE_END()

BOOST_AUTO_TEST_SUITE(PageLayoutAutoMarginsTestSuite)

using namespace page_layout;

BOOST_AUTO_TEST_CASE(test_auto_margins_normal_contained) {
  const Dpi dpi(300, 300);
  const double pxPerMm = 300.0 / 25.4;
  const QRectF origRect(0.0, 0.0, 200.0 * pxPerMm, 290.0 * pxPerMm);
  const ImageTransformation xform(origRect, dpi);

  const QRectF pageRect(xform.resultingRect());
  const QRectF contentRect(15.0 * pxPerMm, 20.0 * pxPerMm, (200.0 - 15.0 - 25.0) * pxPerMm,
                           (290.0 - 20.0 - 30.0) * pxPerMm);

  const Margins m = Utils::calcMarginsMM(xform, pageRect, contentRect);
  BOOST_CHECK_CLOSE(m.left(), 15.0, 0.1);
  BOOST_CHECK_CLOSE(m.top(), 20.0, 0.1);
  BOOST_CHECK_CLOSE(m.right(), 25.0, 0.1);
  BOOST_CHECK_CLOSE(m.bottom(), 30.0, 0.1);
}

BOOST_AUTO_TEST_CASE(test_auto_margins_blank_page_symmetric_and_non_negative) {
  const Dpi dpi(300, 300);
  const double pxPerMm = 300.0 / 25.4;
  const QRectF origRect(0.0, 0.0, 220.0 * pxPerMm, 310.0 * pxPerMm);
  const ImageTransformation xform(origRect, dpi);

  // Offset pageRect (e.g. Page Box auto/manual) with empty contentRect (blank page).
  const QRectF pageRect(10.0 * pxPerMm, 15.0 * pxPerMm, 200.0 * pxPerMm, 280.0 * pxPerMm);
  const QRectF emptyContent;

  const Margins m = Utils::calcMarginsMM(xform, pageRect, emptyContent);
  BOOST_CHECK_GE(m.left(), 0.0);
  BOOST_CHECK_GE(m.top(), 0.0);
  BOOST_CHECK_GE(m.right(), 0.0);
  BOOST_CHECK_GE(m.bottom(), 0.0);
  BOOST_CHECK_CLOSE(m.left(), 100.0, 0.1);
  BOOST_CHECK_CLOSE(m.right(), 100.0, 0.1);
  BOOST_CHECK_CLOSE(m.top(), 140.0, 0.1);
  BOOST_CHECK_CLOSE(m.bottom(), 140.0, 0.1);
}

BOOST_AUTO_TEST_CASE(test_auto_margins_content_overflow_clamped_non_negative) {
  const Dpi dpi(300, 300);
  const double pxPerMm = 300.0 / 25.4;
  const QRectF origRect(0.0, 0.0, 200.0 * pxPerMm, 290.0 * pxPerMm);
  const ImageTransformation xform(origRect, dpi);

  // Content extends outside pageRect on left and top, while staying inside on right and bottom.
  const QRectF pageRect(20.0 * pxPerMm, 25.0 * pxPerMm, 150.0 * pxPerMm, 220.0 * pxPerMm);
  const QRectF contentRect(5.0 * pxPerMm, 10.0 * pxPerMm, 120.0 * pxPerMm, 180.0 * pxPerMm);

  const Margins m = Utils::calcMarginsMM(xform, pageRect, contentRect);
  BOOST_CHECK_EQUAL(m.left(), 0.0);
  BOOST_CHECK_EQUAL(m.top(), 0.0);
  // pageRect.right() = 170mm, contentRect.right() = 125mm => right margin = 45mm (not inflated!)
  BOOST_CHECK_CLOSE(m.right(), 45.0, 0.1);
  // pageRect.bottom() = 245mm, contentRect.bottom() = 190mm => bottom margin = 55mm (not inflated!)
  BOOST_CHECK_CLOSE(m.bottom(), 55.0, 0.1);
}

BOOST_AUTO_TEST_CASE(test_auto_margins_invalid_page_rect_fallback) {
  const Dpi dpi(300, 300);
  const double pxPerMm = 300.0 / 25.4;
  const QRectF origRect(0.0, 0.0, 200.0 * pxPerMm, 290.0 * pxPerMm);
  const ImageTransformation xform(origRect, dpi);

  const QRectF contentRect(20.0 * pxPerMm, 30.0 * pxPerMm, 160.0 * pxPerMm, 230.0 * pxPerMm);
  const Margins m = Utils::calcMarginsMM(xform, QRectF(), contentRect);
  BOOST_CHECK_CLOSE(m.left(), 20.0, 0.1);
  BOOST_CHECK_CLOSE(m.top(), 30.0, 0.1);
  BOOST_CHECK_CLOSE(m.right(), 20.0, 0.1);
  BOOST_CHECK_CLOSE(m.bottom(), 30.0, 0.1);
}

BOOST_AUTO_TEST_CASE(test_auto_margins_deskew_rotation_no_bloat) {
  const Dpi dpi(300, 300);
  const double pxPerMm = 300.0 / 25.4;
  const QRectF origRect(0.0, 0.0, 200.0 * pxPerMm, 290.0 * pxPerMm);
  ImageTransformation xform(origRect, dpi);
  xform.setPostRotation(5.0);

  // Page Box disabled => pageRect == xform.resultingRect() (bloated by rotation).
  const QRectF pageRect(xform.resultingRect());
  QRectF contentRect(0.0, 0.0, 160.0 * pxPerMm, 250.0 * pxPerMm);
  contentRect.moveCenter(pageRect.center());

  const Margins m = Utils::calcMarginsMM(xform, pageRect, contentRect);
  const QSizeF contentSizeMm = Utils::calcRectSizeMM(xform, contentRect);
  const double totalWidthMm = contentSizeMm.width() + m.left() + m.right();
  const double totalHeightMm = contentSizeMm.height() + m.top() + m.bottom();

  BOOST_CHECK_GE(m.left(), 0.0);
  BOOST_CHECK_GE(m.top(), 0.0);
  BOOST_CHECK_GE(m.right(), 0.0);
  BOOST_CHECK_GE(m.bottom(), 0.0);
  // Total hard size stays at the real ~200x290mm page size instead of bloating to ~224x306mm.
  BOOST_CHECK_CLOSE(totalWidthMm, 200.0, 0.5);
  BOOST_CHECK_CLOSE(totalHeightMm, 290.0, 0.5);
}

BOOST_AUTO_TEST_CASE(test_extend_poly_rect_closes_polygon) {
  QPolygonF poly(QRectF(10.0, 20.0, 100.0, 150.0));
  BOOST_REQUIRE_EQUAL(poly.size(), 5);
  Utils::extendPolyRectWithMargins(poly, Margins(5.0, 6.0, 7.0, 8.0));

  BOOST_CHECK_CLOSE(poly[0].x(), 5.0, 0.01);
  BOOST_CHECK_CLOSE(poly[0].y(), 14.0, 0.01);
  BOOST_CHECK_CLOSE(poly[2].x(), 117.0, 0.01);
  BOOST_CHECK_CLOSE(poly[2].y(), 178.0, 0.01);
  BOOST_CHECK_CLOSE(poly[4].x(), poly[0].x(), 0.01);
  BOOST_CHECK_CLOSE(poly[4].y(), poly[0].y(), 0.01);
}

BOOST_AUTO_TEST_CASE(test_soft_margins_asymmetric_hard_margins) {
  const QSizeF hardSizeMm(200.0, 280.0);
  const QSizeF aggregateHardSizeMm(220.0, 300.0);
  const QRectF pageRect(0.0, 0.0, 2000.0, 2800.0);
  // Content: left=30mm, width=80mm, right=90mm => centerX = 70mm (35% of 200mm)
  //          top=40mm, height=100mm, bottom=140mm => centerY = 90mm (32.14% of 280mm)
  const QRectF contentRect(300.0, 400.0, 800.0, 1000.0);
  const QSizeF contentSizeMm(80.0, 100.0);
  const Margins hardMarginsMm(30.0, 40.0, 90.0, 140.0);

  const Alignment origAlign(Alignment::VORIGINAL, Alignment::HORIGINAL);
  const Margins softOrig = Utils::calcSoftMarginsMM(hardSizeMm, aggregateHardSizeMm, origAlign, contentRect,
                                                    contentSizeMm, pageRect, &hardMarginsMm);
  // Target content center X = 0.35 * 220 = 77mm => softLeft = 77 - (30 + 40) = 7mm, softRight = 13mm.
  BOOST_CHECK_CLOSE(softOrig.left(), 7.0, 0.1);
  BOOST_CHECK_CLOSE(softOrig.right(), 13.0, 0.1);

  const Alignment autoAlign(Alignment::VAUTO, Alignment::HAUTO);
  const Margins softAuto = Utils::calcSoftMarginsMM(hardSizeMm, aggregateHardSizeMm, autoAlign, contentRect,
                                                    contentSizeMm, pageRect, &hardMarginsMm);
  // 3 * 7 >= 13 and 3 * 13 >= 7 => HCENTER (10mm / 10mm) instead of slamming LEFT (0mm / 20mm).
  BOOST_CHECK_CLOSE(softAuto.left(), 10.0, 0.1);
  BOOST_CHECK_CLOSE(softAuto.right(), 10.0, 0.1);
}

BOOST_AUTO_TEST_CASE(test_settings_invalidated_content_size_ignored_in_aggregate) {
  Settings settings;
  const PageId page1(ImageId("page1.png"), PageId::SINGLE_PAGE);
  const PageId page2(ImageId("page2.png"), PageId::SINGLE_PAGE);

  settings.setPageParams(page1, Params(Margins(10.0, 5.0, 10.0, 5.0), QRectF(0, 0, 1000, 1500),
                                       QRectF(100, 100, 800, 1300), QSizeF(150.0, 220.0),
                                       Alignment(Alignment::VCENTER, Alignment::HCENTER), false));
  settings.setPageAutoMarginsEnabled(page2, true);
  settings.setHardMarginsMM(page2, Margins(500.0, 500.0, 500.0, 500.0));
  settings.invalidateContentSize(page2);

  // Page 2 has invalid contentSizeMM => must contribute 0, not (-1 + 1000) = 999mm!
  const QSizeF agg = settings.getAggregateHardSizeMM();
  BOOST_CHECK_CLOSE(agg.width(), 170.0, 0.01);
  BOOST_CHECK_CLOSE(agg.height(), 230.0, 0.01);

  // If all pages are invalidated, aggregate hard size is (0, 0), never negative.
  settings.invalidateContentSize(page1);
  const QSizeF aggEmpty = settings.getAggregateHardSizeMM();
  BOOST_CHECK_EQUAL(aggEmpty.width(), 0.0);
  BOOST_CHECK_EQUAL(aggEmpty.height(), 0.0);
}

BOOST_AUTO_TEST_SUITE_END()
