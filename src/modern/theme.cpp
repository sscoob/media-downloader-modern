/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"
#include "motion.h"
#include "widgets.h"

#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QHeaderView>
#include <QImageReader>
#include <QBuffer>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMainWindow>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTimer>
#include <QVector>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#endif

namespace modern
{
namespace
{
	Tokens g_tokens ;

	struct Relabel
	{
		QPointer< QWidget > widget ;
		QString english ;
		QString better ;
	} ;

	QVector< Relabel > g_relabels ;

	struct ThemeListener
	{
		QPointer< QObject > owner ;
		std::function< void() > callback ;
	} ;

	QVector< ThemeListener > g_themeListeners ;
	QVector< QPointer< QWidget > > g_overlays ;
	QHash< QString,QPixmap > g_pixmapCache ;

	QColor mix( const QColor& a,const QColor& b,qreal t )
	{
		return blend( a,b,t ) ;
	}

	qreal luminance( const QColor& c )
	{
		auto lin = []( qreal v ){

			return v <= 0.03928 ? v / 12.92 : std::pow( ( v + 0.055 ) / 1.055,2.4 ) ;
		} ;

		return 0.2126 * lin( c.redF() ) + 0.7152 * lin( c.greenF() ) + 0.0722 * lin( c.blueF() ) ;
	}

	qreal contrastRatio( const QColor& a,const QColor& b )
	{
		auto l1 = luminance( a ) ;
		auto l2 = luminance( b ) ;

		if( l1 < l2 ){

			std::swap( l1,l2 ) ;
		}

		return ( l1 + 0.05 ) / ( l2 + 0.05 ) ;
	}

	Tokens darkTokens()
	{
		Tokens t ;
		t.dark        = true ;
		t.window      = QColor( 0x0C,0x0C,0x0D ) ;
		t.sidebar     = QColor( 0x11,0x11,0x12 ) ;
		t.surface     = QColor( 0x16,0x16,0x18 ) ;
		t.field       = QColor( 0x1C,0x1C,0x1F ) ;
		t.hover       = QColor( 0x27,0x27,0x2A ) ;
		t.border      = QColor( 0x2C,0x2C,0x30 ) ;
		t.text        = QColor( 0xF5,0xF5,0xF6 ) ;
		t.muted       = QColor( 0x9D,0x9D,0xA4 ) ;
		t.disabled    = mix( t.window,t.muted,0.6 ) ;
		t.accent      = QColor( 0xFF,0x5C,0x28 ) ;
		t.accentHover = QColor( 0xFF,0x75,0x47 ) ;
		t.accentText  = QColor( 0x12,0x0A,0x06 ) ;
		t.success     = QColor( 0x3D,0xD6,0x8C ) ;
		t.danger      = QColor( 0xFF,0x6B,0x6B ) ;
		t.switchOff   = QColor( 0x7C,0x7C,0x82 ) ;
		t.switchKnob  = Qt::white ;
		return t ;
	}

	Tokens pureDarkTokens()
	{
		auto t        = darkTokens() ;
		t.window      = Qt::black ;
		t.sidebar     = Qt::black ;
		t.switchOff   = QColor( 0x7C,0x7C,0x82 ) ;
		t.switchKnob  = Qt::white ;
		return t ;
	}

	Tokens lightTokens()
	{
		Tokens t ;
		t.dark        = false ;
		t.window      = QColor( 0xFF,0xFF,0xFF ) ;
		t.sidebar     = QColor( 0xF6,0xF6,0xF7 ) ;
		t.surface     = QColor( 0xF9,0xF9,0xFA ) ;
		t.field       = QColor( 0xF1,0xF1,0xF3 ) ;
		t.hover       = QColor( 0xE8,0xE8,0xEB ) ;
		t.border      = QColor( 0xE1,0xE1,0xE5 ) ;
		t.text        = QColor( 0x0E,0x0E,0x10 ) ;
		t.muted       = QColor( 0x63,0x63,0x6B ) ;
		t.disabled    = mix( t.window,t.muted,0.6 ) ;
		t.accent      = QColor( 0xFF,0x5C,0x28 ) ;
		t.accentHover = QColor( 0xF0,0x4C,0x17 ) ;
		t.accentText  = QColor( 0x12,0x0A,0x06 ) ;
		t.success     = QColor( 0x12,0x70,0x42 ) ;
		t.danger      = QColor( 0xC9,0x2A,0x2A ) ;
		t.switchOff   = QColor( 0x7C,0x7C,0x82 ) ;
		t.switchKnob  = Qt::white ;
		return t ;
	}

	// User made theme files only know about a QPalette, everything else is mixed from it.
	Tokens fromPalette( const QPalette& p )
	{
		const auto window = p.color( QPalette::Window ) ;
		const auto text   = p.color( QPalette::WindowText ) ;

		auto t = window.lightness() < text.lightness() ? darkTokens() : lightTokens() ;

		t.window     = window ;
		t.text       = text ;
		t.sidebar    = mix( window,text,0.03 ) ;
		t.surface    = mix( window,text,0.05 ) ;
		t.field      = p.color( QPalette::Base ) == window ? mix( window,text,0.08 ) : p.color( QPalette::Base ) ;
		t.hover      = mix( window,text,0.13 ) ;
		t.border     = mix( window,text,0.17 ) ;
		t.muted      = mix( window,text,0.65 ) ;
		t.disabled   = mix( t.window,t.muted,0.6 ) ;
		t.accent     = p.color( QPalette::Highlight ) ;
		t.switchOff  = QColor( 0x7C,0x7C,0x82 ) ;
		t.switchKnob = Qt::white ;

		t.accentHover = t.dark ? t.accent.lighter( 115 ) : t.accent.darker( 110 ) ;
		t.accentText  = p.color( QPalette::HighlightedText ) ;

		if( contrastRatio( t.accent,t.accentText ) < 4.5 ){

			t.accentText = luminance( t.accent ) > 0.179 ? QColor( 0x12,0x0A,0x06 ) : Qt::white ;
		}

		return t ;
	}

	bool systemIsDark()
	{
#if QT_VERSION >= QT_VERSION_CHECK( 6,5,0 )
		return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark ;
#else
		const QPalette p ;
		return p.color( QPalette::Window ).lightness() < p.color( QPalette::WindowText ).lightness() ;
#endif
	}

	void setPalette( QApplication& app,const Tokens& t )
	{
		QPalette p ;

		p.setColor( QPalette::Window,t.window ) ;
		p.setColor( QPalette::WindowText,t.text ) ;
		p.setColor( QPalette::Base,t.field ) ;
		p.setColor( QPalette::AlternateBase,t.surface ) ;
		p.setColor( QPalette::ToolTipBase,t.surface ) ;
		p.setColor( QPalette::ToolTipText,t.text ) ;
		p.setColor( QPalette::Text,t.text ) ;
		p.setColor( QPalette::Button,t.field ) ;
		p.setColor( QPalette::ButtonText,t.text ) ;
		p.setColor( QPalette::BrightText,t.danger ) ;
		p.setColor( QPalette::Link,t.dark ? t.accent : QColor( 0xB4,0x39,0x10 ) ) ;
		p.setColor( QPalette::Highlight,t.accent ) ;
		p.setColor( QPalette::HighlightedText,t.accentText ) ;
		p.setColor( QPalette::PlaceholderText,t.muted ) ;
		p.setColor( QPalette::Disabled,QPalette::Text,t.disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::WindowText,t.disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::ButtonText,t.disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::HighlightedText,t.disabled ) ;

		app.setPalette( p ) ;
	}

	QString styleSheet( const Tokens& t )
	{
		QString s = R"(
* { outline: 0; }
QMainWindow, QWidget[modern="host"], logWindow { background: @window; }
QToolTip { color: @text; background: @surface; border: 1px solid @border; padding: 6px 8px; }

QTabWidget::pane { border: 0; background: transparent; }

QFrame[modern="sidebar"] { background: @sidebar; border: 0; border-right: 1px solid @border; }
QFrame[modern="sidebar"][rtl="true"] { border-right: none; border-left: 1px solid @border; }
QFrame[modern="card"] { background: @surface; border: 1px solid @border; border-radius: 14px; }
QFrame[modern="dialog"] { background: @surface; border: 1px solid @border; border-radius: 18px; }
QFrame[modern="sheet"] { background: @window; border: 0; }
QFrame[modern="line"] { background: @border; border: 0; max-height: 1px; min-height: 1px; }

QLabel { background: transparent; border: 0; color: @text; }
QLabel:disabled { color: @disabled; }
QLabel[modern="heading"] { font-size: 24px; font-weight: 600; }
QLabel[modern="brand"] { font-size: 14px; font-weight: 600; }
QLabel[modern="section"] { font-size: 15px; font-weight: 600; }
QLabel[modern="caption"] { color: @muted; }
QLabel[modern="error"] { color: @danger; }
QLabel[modern="key"] { background: @field; border: 1px solid @border; border-bottom-width: 2px; border-radius: 7px; padding: 3px 10px; font-weight: 600; }
QLabel[modern="pill"] { background: @field; border: 1px solid @border; border-radius: 10px; padding: 2px 9px; color: @muted; font-size: 11px; font-weight: 600; }
QLabel[modern="accentPill"] { background: @accentSoft; border: 1px solid @accentBorder; border-radius: 11px; padding: 3px 10px; color: @accent; font-size: 11px; font-weight: 600; }

QLineEdit, QComboBox, QPlainTextEdit, QTextEdit {
	background: @field; color: @text; border: 1px solid @border; border-radius: 10px;
	selection-background-color: @accent; selection-color: @accentText;
}
QLineEdit { padding: 0 12px; min-height: 36px; }
QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid @accent; }
QLineEdit:disabled, QComboBox:disabled { color: @disabled; }
QLineEdit[modern="bare"] { background: transparent; border: 0; padding: 0 4px; font-size: 15px; min-height: 44px; }
QPlainTextEdit, QTextEdit { padding: 10px; }
QPlainTextEdit[modern="log"] { background: @surface; border: 1px solid @border; border-radius: 14px; color: @muted; }
QTextBrowser { background: transparent; border: 0; }
QTextBrowser:focus { border: 0; }

QComboBox { padding: 0 12px; min-height: 36px; }
QComboBox::drop-down { border: 0; width: 30px; }
QComboBox::down-arrow { image: none; width: 0px; height: 0px; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @border; border-radius: 10px; padding: 4px;
	selection-background-color: @hover; selection-color: @text; }
QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 8px; border-radius: 7px; }

/* Buttons, switches and radio buttons are painted in motion.cpp, this only sets their size */
QPushButton { border: 1px solid transparent; padding: 0 16px; min-height: 36px; }
QPushButton[modern="primary"] { font-weight: 600; padding: 0 20px; }
QPushButton[modern="ghost"] { padding: 0 10px; }
QPushButton[modern="icon"] { padding: 0; min-width: 36px; max-width: 36px; }
QPushButton[modern="chip"] { min-height: 32px; padding: 0 10px; }
QPushButton[modern="nav"] { min-height: 40px; padding: 0; }
QPushButton::menu-indicator { image: none; width: 0; }
QPushButton[hasMenu="true"] { padding-right: 30px; }
QPushButton[hasMenu="true"][rtl="true"] { padding-right: 14px; padding-left: 30px; }

QCheckBox, QRadioButton { background: transparent; spacing: 10px; min-height: 28px; color: @text; }
QCheckBox::indicator { width: 38px; height: 22px; }
QRadioButton::indicator { width: 20px; height: 20px; }

QTableView, QTableWidget { background: transparent; border: 0; gridline-color: transparent; color: @text; selection-background-color: @hover; selection-color: @text; }
QTableView::item { padding: 0 10px; border: 0; border-bottom: 1px solid @border; }
QTableView::item:selected { background: @hover; color: @text; }
QTableView[modern="cards"] { selection-background-color: transparent; }
QTableView[modern="cards"]::item, QTableView[modern="cards"]::item:selected { background: transparent; border: 0; padding: 0; }
QTableView::item:disabled { color: @disabled; }
QHeaderView { background: transparent; border: 0; }
QHeaderView::section { background: transparent; color: @muted; border: 0; border-bottom: 1px solid @border; padding: 8px 10px; font-weight: 600; }
QTableCornerButton::section { background: transparent; border: 0; }

QProgressBar { background: @hover; border: 0; border-radius: 3px; min-height: 6px; max-height: 6px; }
QProgressBar::chunk { background: @accent; border-radius: 3px; }

QScrollArea { background: transparent; border: 0; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle { background: @border; border-radius: 3px; }
QScrollBar::handle:vertical { min-height: 36px; }
QScrollBar::handle:horizontal { min-width: 36px; }
QScrollBar::handle:hover { background: @muted; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }

QMenu { background: @surface; color: @text; border: 1px solid @border; padding: 6px; }
QMenu::item { padding: 8px 28px 8px 14px; border-radius: 7px; }
QMenu::item:selected { background: @hover; }
QMenu::item:disabled { color: @muted; }
QMenu::separator { height: 1px; background: @border; margin: 6px 8px; }
)" ;
		const QColor accentSoft   = mix( t.surface,t.accent,t.dark ? 0.14 : 0.10 ) ;
		const QColor accentBorder = mix( t.border,t.accent,t.dark ? 0.45 : 0.40 ) ;

		struct { const char * name ; QColor color ; } const all[] = {
			// longer names first: "@accent" is a prefix of "@accentHover"
			{ "@accentBorder",accentBorder },
			{ "@accentHover",t.accentHover },
			{ "@accentSoft",accentSoft },
			{ "@accentText",t.accentText },
			{ "@accent",t.accent },
			{ "@window",t.window },
			{ "@sidebar",t.sidebar },
			{ "@surface",t.surface },
			{ "@field",t.field },
			{ "@hover",t.hover },
			{ "@border",t.border },
			{ "@text",t.text },
			{ "@muted",t.muted },
			{ "@success",t.success },
			{ "@danger",t.danger },
			{ "@disabled",t.disabled } } ;

		for( const auto& it : all ){

			s.replace( it.name,it.color.name() ) ;
		}

		return s ;
	}

	QString textOf( QWidget * w )
	{
		if( auto a = qobject_cast< QAbstractButton * >( w ) ){

			return a->text() ;

		}else if( auto b = qobject_cast< QLabel * >( w ) ){

			return b->text() ;
		}else{
			return {} ;
		}
	}

	void apply( Relabel& e )
	{
		if( !e.widget ){

			return ;
		}

		const auto current = textOf( e.widget ) ;

		if( current == e.english ){

			const auto key = e.widget->property( prop::sourceKey ).toByteArray() ;

			if( !key.isEmpty() ){

				e.better = QObject::tr( key.constData() ) ;
			}

			if( auto a = qobject_cast< QAbstractButton * >( e.widget.data() ) ){

				a->setText( e.better ) ;

			}else if( auto b = qobject_cast< QLabel * >( e.widget.data() ) ){

				b->setText( e.better ) ;
			}
		}else if( !current.isEmpty() ){

			e.better = current ;
		}
	}

	// Keeps a page sized sheet on top of a page and in sync with the widget
	// the download code shows and hides.
	class OverlaySync : public QObject
	{
	public:
		OverlaySync( QFrame * sheet,QWidget * page,QWidget * trigger ) :
			QObject( sheet ),m_sheet( sheet ),m_page( page ),m_trigger( trigger )
		{
			page->installEventFilter( this ) ;
			trigger->installEventFilter( this ) ;

			sheet->setGeometry( page->rect() ) ;
			sheet->setVisible( !trigger->isHidden() ) ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( m_page && o == m_page.data() && e->type() == QEvent::Resize ){

				m_sheet->setGeometry( m_page->rect() ) ;

			}else if( m_trigger && o == m_trigger.data() ){

				// ShowToParent and HideToParent fire even while the page itself is hidden
				if( e->type() == QEvent::ShowToParent || e->type() == QEvent::HideToParent ){

					this->sync() ;
				}
			}

			return false ;
		}
	protected:
		virtual void sync()
		{
			if( !m_page || !m_trigger ){

				return ;
			}

			auto visible = !m_trigger->isHidden() ;

			auto appears = visible && m_sheet->isHidden() ;

			m_sheet->setGeometry( m_page->rect() ) ;
			m_sheet->setVisible( visible ) ;

			if( visible ){

				m_sheet->raise() ;
			}

			if( appears ){

				reveal( m_sheet,14 ) ;
			}
		}
		QFrame * m_sheet ;
		QPointer< QWidget > m_page ;
		QPointer< QWidget > m_trigger ;
	} ;

	// Darkens the page behind a dialog
	class Scrim : public QFrame
	{
	public:
		Scrim( QWidget * page ) : QFrame( page )
		{
			m_shade = new Ease( this,quick + 20,[ this ](){

				if( m_shade->target() <= 0 && m_shade->value() <= 0 ){

					this->hide() ;
				}

				this->update() ;
			} ) ;
		}
		~Scrim() override
		{
			if( qApp ){

				qApp->removeEventFilter( this ) ;
			}
		}
		void setDialog( QFrame * e )
		{
			m_dialog = e ;
		}
		void setCancelButton( QAbstractButton * b )
		{
			m_cancel = b ;
		}
		bool isOpen() const
		{
			return m_open ;
		}
		void open( bool e )
		{
			if( !m_dialog || e == m_open ){

				return ;
			}

			m_open = e ;

			this->setAttribute( Qt::WA_TransparentForMouseEvents,!e ) ;

			if( e ){

				m_prevFocus = QApplication::focusWidget() ;
			}

			m_dialog->setVisible( e ) ;

			if( e ){

				this->show() ;
				this->raise() ;

				if( qApp ){

					qApp->installEventFilter( this ) ;
				}

				reveal( m_dialog,18 ) ;

				QPointer< QFrame > dialog( m_dialog ) ;

				QTimer::singleShot( 0,m_dialog,[ this,dialog ](){

					if( !m_open || !dialog || !dialog->isVisible() ){

						return ;
					}

					auto fw = QApplication::focusWidget() ;

					if( fw && ( fw == dialog || dialog->isAncestorOf( fw ) ) ){

						return ;
					}

					QWidget * target = nullptr ;

					for( auto le : dialog->findChildren< QLineEdit * >() ){

						if( le->isVisible() && le->isEnabled() && !le->isReadOnly() && le->focusPolicy() != Qt::NoFocus ){

							target = le ;
							break ;
						}
					}

					if( !target ){

						for( auto btn : dialog->findChildren< QAbstractButton * >() ){

							if( btn->isVisible() && btn->isEnabled() && btn->focusPolicy() != Qt::NoFocus ){

								target = btn ;
								break ;
							}
						}
					}

					if( target ){

						target->setFocus( Qt::OtherFocusReason ) ;
					}
				} ) ;
			}else{

				if( qApp ){

					qApp->removeEventFilter( this ) ;
				}

				if( m_prevFocus && m_prevFocus->isVisible() && m_prevFocus->isEnabled() ){

					m_prevFocus->setFocus( Qt::OtherFocusReason ) ;
				}

				m_prevFocus.clear() ;
			}

			m_shade->to( e ) ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( !m_open || !this->isVisible() || !m_dialog || e->type() != QEvent::KeyPress ){

				return false ;
			}

			auto ke = static_cast< QKeyEvent * >( e ) ;

			if( ke->key() != Qt::Key_Tab && ke->key() != Qt::Key_Backtab ){

				return false ;
			}

			if( ke->modifiers() & ( Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier ) ){

				return false ;
			}

			if( QApplication::activePopupWidget() || QApplication::activeModalWidget() ){

				return false ;
			}

			auto w = qobject_cast< QWidget * >( o ) ;

			if( !w || w->window() != this->window() ){

				return false ;
			}

			const bool forward = ( ke->key() == Qt::Key_Tab ) && !( ke->modifiers() & Qt::ShiftModifier ) ;

			QVector< QWidget * > chain ;
			QWidget * cur = m_dialog ;

			while( cur ){

				if( cur != m_dialog && m_dialog->isAncestorOf( cur ) ){

					if( cur->isVisibleTo( m_dialog ) && cur->isEnabled() && ( cur->focusPolicy() & Qt::TabFocus ) == Qt::TabFocus ){

						chain.push_back( cur ) ;
					}
				}

				cur = cur->nextInFocusChain() ;

				if( cur == m_dialog ){

					break ;
				}
			}

			if( !chain.isEmpty() ){

				auto fw = QApplication::focusWidget() ;
				int idx = chain.indexOf( fw ) ;

				if( idx < 0 && fw ){

					for( int i = 0 ; i < chain.size() ; ++i ){

						if( chain[ i ]->focusProxy() == fw || chain[ i ]->isAncestorOf( fw ) ){

							idx = i ;
							break ;
						}
					}
				}

				int nextIdx = 0 ;

				if( idx >= 0 ){

					nextIdx = forward ? ( idx + 1 ) % chain.size() : ( idx - 1 + chain.size() ) % chain.size() ;
				}else{

					nextIdx = forward ? 0 : chain.size() - 1 ;
				}

				chain[ nextIdx ]->setFocus( forward ? Qt::TabFocusReason : Qt::BacktabFocusReason ) ;
			}

			ke->accept() ;
			return true ;
		}
	protected:
		void paintEvent( QPaintEvent * ) override
		{
			const qreal v = m_shade->value() ;
			const auto& t = tokens() ;

			QPainter p( this ) ;
			p.setRenderHint( QPainter::Antialiasing ) ;
			p.fillRect( this->rect(),QColor( 0,0,0,qRound( ( t.dark ? 168 : 115 ) * v ) ) ) ;

			if( m_dialog && m_dialog->isVisible() && v > 0.01 ){

				const QRectF dr( m_dialog->geometry() ) ;
				p.setPen( Qt::NoPen ) ;

				// Soft layered elevation shadow so floating overlays lift off the canvas
				struct ShadowRing { qreal spread ; qreal yOff ; int alpha ; } const rings[] = {
					{ 20.0,10.0,t.dark ? 34 : 18 },
					{ 12.0,6.0,t.dark ? 48 : 26 },
					{ 5.0,2.0,t.dark ? 64 : 34 },
				} ;

				for( const auto& ring : rings ){

					QColor c( 0,0,0,qRound( ring.alpha * v ) ) ;
					p.setBrush( c ) ;
					p.drawRoundedRect( dr.adjusted( -ring.spread,-ring.spread * 0.4 + ring.yOff,
									ring.spread,ring.spread + ring.yOff ),
							   16.0 + ring.spread * 0.35,16.0 + ring.spread * 0.35 ) ;
				}
			}
		}
		void mousePressEvent( QMouseEvent * e ) override
		{
			if( m_open && m_dialog && m_cancel && !m_dialog->geometry().contains( e->pos() ) ){

				if( m_cancel->isVisible() && m_cancel->isEnabled() ){

					m_cancel->click() ;
					e->accept() ;
					return ;
				}
			}

			QFrame::mousePressEvent( e ) ;
		}
	private:
		QPointer< QFrame > m_dialog ;
		QPointer< QAbstractButton > m_cancel ;
		QPointer< QWidget > m_prevFocus ;
		Ease * m_shade ;
		bool m_open = false ;
	} ;

	class DialogSync : public OverlaySync
	{
	public:
		DialogSync( Scrim * scrim,QWidget * page,QWidget * trigger ) :
			OverlaySync( scrim,page,trigger ),m_scrim( scrim )
		{
			scrim->hide() ;

			this->sync() ;
		}
	protected:
		void sync() override
		{
			if( !m_page || !m_trigger ){

				return ;
			}

			m_sheet->setGeometry( m_page->rect() ) ;

			m_scrim->open( !m_trigger->isHidden() ) ;
		}
	private:
		Scrim * m_scrim ;
	} ;
}

const Tokens& tokens()
{
	return g_tokens ;
}

void applyTheme( QApplication& app,const QString& name,bool customized,const QString& toolTip )
{
	auto dark = systemIsDark() ;

	app.setStyle( QStyleFactory::create( "Fusion" ) ) ;

	if( name == "Platform Default" ){

		g_tokens = dark ? darkTokens() : lightTokens() ;

	}else if( name == "Light" ){

		g_tokens = lightTokens() ;

	}else if( customized ){

		g_tokens = fromPalette( app.palette() ) ;

	}else if( name == "Dark" ){

		g_tokens = darkTokens() ;

	}else if( name == "Pure Dark" ){

		g_tokens = pureDarkTokens() ;
	}else{
		g_tokens = fromPalette( app.palette() ) ;
	}

	g_pixmapCache.clear() ;

	setPalette( app,g_tokens ) ;

	auto font = app.font() ;

	if( font.pointSizeF() < 9.75 ){

		font.setPointSizeF( 9.75 ) ;
	}

	app.setFont( font ) ;

	app.setStyleSheet( styleSheet( g_tokens ) + toolTip ) ;

	static bool installed = false ;

	if( !installed ){

		installed = true ;

		installMotion( app ) ;
	}
}

void onThemeChanged( QObject * owner,std::function< void() > callback )
{
	g_themeListeners.push_back( { owner,std::move( callback ) } ) ;
}

bool hasActiveOverlay( QWidget * window )
{
	for( int i = g_overlays.size() - 1 ; i >= 0 ; i-- ){

		auto w = g_overlays[ i ] ;

		if( !w ){

			g_overlays.removeAt( i ) ;
			continue ;
		}

		if( w->isVisible() && ( !window || w->window() == window ) ){

			if( auto scrim = dynamic_cast< Scrim * >( w.data() ) ){

				if( !scrim->isOpen() ){

					continue ;
				}
			}

			return true ;
		}
	}

	return false ;
}

void setOverlayCancel( QWidget * dialog,QAbstractButton * button )
{
	if( !dialog ){

		return ;
	}

	if( auto scrim = dynamic_cast< Scrim * >( dialog->parentWidget() ) ){

		scrim->setCancelButton( button ) ;
	}
}

void refreshTheme( QWidget * window )
{
	if( !window ){

		return ;
	}

	// Re-tint all role-tagged buttons
	for( auto b : window->findChildren< QAbstractButton * >() ){

		auto iconName = b->property( "iconName" ).toString() ;
		auto kind = b->property( "modern" ).toString() ;

		if( !iconName.isEmpty() && !kind.isEmpty() && kind != "nav" ){

			Role role = Role::Secondary ;

			if( kind == "primary" ){ role = Role::Primary ; }
			else if( kind == "ghost" ){ role = Role::Ghost ; }
			else if( kind == "icon" ){ role = Role::Icon ; }
			else if( kind == "danger" ){ role = Role::Danger ; }

			setRole( b,role,iconName ) ;
		}
	}

	// Notify registered theme-aware listeners
	for( int i = g_themeListeners.size() - 1 ; i >= 0 ; i-- ){

		if( !g_themeListeners[ i ].owner ){

			g_themeListeners.removeAt( i ) ;
			continue ;
		}

		const auto callback = g_themeListeners[ i ].callback ;
		callback() ;
	}

	applyWindowChrome( window ) ;

	window->update() ;
}

void applyWindowChrome( QWidget * window )
{
	if( !window ){

		return ;
	}

	if( auto mw = qobject_cast< QMainWindow * >( window ) ){

		if( auto cw = mw->centralWidget() ){

			if( cw->property( prop::modern ).toString() != QLatin1String( "host" ) ){

				cw->setProperty( prop::modern,"host" ) ;
				cw->style()->unpolish( cw ) ;
				cw->style()->polish( cw ) ;
			}
		}
	}

#ifdef Q_OS_WIN
	auto hwnd = reinterpret_cast< HWND >( window->winId() ) ;

	auto toRef = []( const QColor& c ){

		return static_cast< COLORREF >( RGB( c.red(),c.green(),c.blue() ) ) ;
	} ;

	const BOOL dark        = g_tokens.dark ;
	const COLORREF caption = toRef( g_tokens.sidebar ) ;
	const COLORREF text    = toRef( g_tokens.text ) ;

	DwmSetWindowAttribute( hwnd,20,&dark,sizeof( dark ) ) ;
	DwmSetWindowAttribute( hwnd,35,&caption,sizeof( caption ) ) ;
	DwmSetWindowAttribute( hwnd,36,&text,sizeof( text ) ) ;
#endif
}

QPixmap pixmap( const QString& name,const QColor& color,int size )
{
	// Rendered large enough for every common display scale
	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;

	auto key = name + color.name( QColor::HexArgb ) + QString::number( size ) + "@" + QString::number( scale ) ;

	auto it = g_pixmapCache.constFind( key ) ;

	if( it != g_pixmapCache.constEnd() ){

		return it.value() ;
	}

	QFile f( ":/modern/" + name + ".svg" ) ;

	if( !f.open( QIODevice::ReadOnly ) ){

		return {} ;
	}

	auto data = f.readAll().replace( "currentColor",color.name().toUtf8() ) ;

	QBuffer buffer( &data ) ;

	buffer.open( QIODevice::ReadOnly ) ;

	QImageReader reader( &buffer,"svg" ) ;

	reader.setScaledSize( QSize( qRound( size * scale ),qRound( size * scale ) ) ) ;

	auto m = QPixmap::fromImage( reader.read() ) ;

	m.setDevicePixelRatio( scale ) ;

	g_pixmapCache.insert( key,m ) ;

	return m ;
}

QIcon icon( const QString& name,const QColor& color )
{
	auto normal = color.isValid() ? color : g_tokens.text ;

	QIcon m ;

	for( int size : { 16,18,20,24,32,48 } ){

		m.addPixmap( pixmap( name,normal,size ),QIcon::Normal ) ;
		m.addPixmap( pixmap( name,g_tokens.disabled,size ),QIcon::Disabled ) ;
	}

	return m ;
}

// Buttons draw text too close to their icon: the gap is part of the icon
static QIcon spacedIcon( const QString& name,const QColor& color )
{
	auto add = []( const QPixmap& e ){

		auto scale = e.devicePixelRatio() ;

		QPixmap m( QSize( qRound( 24 * scale ),qRound( 18 * scale ) ) ) ;

		m.setDevicePixelRatio( scale ) ;
		m.fill( Qt::transparent ) ;

		QPainter( &m ).drawPixmap( QGuiApplication::isRightToLeft() ? 6 : 0,0,e ) ;

		return m ;
	} ;

	QIcon m ;

	m.addPixmap( add( pixmap( name,color,18 ) ),QIcon::Normal ) ;
	m.addPixmap( add( pixmap( name,g_tokens.disabled,18 ) ),QIcon::Disabled ) ;

	return m ;
}

static QIcon singleIcon( const QString& name,const QColor& color,int size )
{
	QIcon m ;

	m.addPixmap( pixmap( name,color,size ),QIcon::Normal ) ;
	m.addPixmap( pixmap( name,g_tokens.disabled,size ),QIcon::Disabled ) ;

	return m ;
}

void setRole( QAbstractButton * w,Role role,const QString& iconName )
{
	const char * names[] = { "primary","secondary","ghost","icon","danger" } ;

	w->setProperty( "modern",names[ static_cast< int >( role ) ] ) ;
	w->setCursor( Qt::PointingHandCursor ) ;
	w->setMinimumSize( 0,0 ) ;
	w->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;

	// Already polished widgets do not notice a new property on their own
	w->style()->unpolish( w ) ;
	w->style()->polish( w ) ;

	auto onlyIcon = role == Role::Icon ;

	w->setProperty( "iconName",iconName ) ;

	if( !iconName.isEmpty() ){

		auto c = g_tokens.text ;

		if( role == Role::Primary ){

			c = g_tokens.accentText ;

		}else if( role == Role::Danger ){

			c = g_tokens.danger ;

		}else if( role == Role::Ghost || role == Role::Icon ){

			c = g_tokens.muted ;
		}

		w->setIcon( onlyIcon ? singleIcon( iconName,c,18 ) : spacedIcon( iconName,c ) ) ;
	}

	w->setIconSize( { onlyIcon ? 18 : 24,18 } ) ;

	if( role == Role::Icon && w->accessibleName().isEmpty() ){

		w->setAccessibleName( w->toolTip() ) ;
	}
}

static QLabel * label( const QString& text,QWidget * parent,const char * kind )
{
	auto m = new QLabel( text,parent ) ;

	m->setProperty( "modern",kind ) ;

	return m ;
}

QLabel * heading( const QString& text,QWidget * parent )
{
	auto m = label( text,parent,"heading" ) ;

	m->setWordWrap( true ) ;

	return m ;
}

QLabel * caption( const QString& text,QWidget * parent )
{
	auto m = label( text,parent,"caption" ) ;

	m->setWordWrap( true ) ;

	return m ;
}

QFrame * card( QWidget * parent )
{
	auto m = new QFrame( parent ) ;

	m->setProperty( "modern","card" ) ;

	return m ;
}

QVBoxLayout * pageLayout( QWidget * page )
{
	auto m = new QVBoxLayout( page ) ;

	auto fit = [ page,m ](){

		const bool compact = page->width() < 760 ;
		const int side = compact ? 18 : pageMarginH ;
		m->setContentsMargins( side,compact ? 16 : pageMarginTop,side,compact ? 16 : pageMarginBottom ) ;
		m->setSpacing( compact ? 10 : 14 ) ;
	} ;
	new Watch( page,{ QEvent::Resize },fit ) ;
	fit() ;

	return m ;
}

void styleTable( QTableWidget * t,int rowHeight )
{
	t->setShowGrid( false ) ;
	t->setFrameShape( QFrame::NoFrame ) ;
	t->setVerticalScrollMode( QAbstractItemView::ScrollPerPixel ) ;
	t->setHorizontalScrollMode( QAbstractItemView::ScrollPerPixel ) ;
	t->verticalHeader()->hide() ;
	t->horizontalHeader()->setHighlightSections( false ) ;
	t->setMinimumSize( 0,0 ) ;
	t->setMaximumSize( QWIDGETSIZE_MAX,QWIDGETSIZE_MAX ) ;
	t->setSizePolicy( QSizePolicy::Expanding,QSizePolicy::Expanding ) ;

	if( rowHeight > 0 ){

		t->verticalHeader()->setMinimumSectionSize( rowHeight ) ;
	}
}

void relabel( QWidget * w,const char * english,const QString& better )
{
	g_relabels.push_back( { w,english,better } ) ;

	apply( g_relabels.last() ) ;
}

void retranslate()
{
	for( int i = g_relabels.size() - 1 ; i >= 0 ; i-- ){

		if( !g_relabels[ i ].widget ){

			g_relabels.removeAt( i ) ;
			continue ;
		}

		apply( g_relabels[ i ] ) ;
	}
}

QFrame * fullPageOverlay( QWidget * page,QWidget * trigger )
{
	auto sheet = new QFrame( page ) ;

	sheet->setProperty( "modern","sheet" ) ;

	// The trigger is itself the container of a full page view
	if( trigger->parentWidget() != sheet ){

		auto hidden = trigger->isHidden() ;

		trigger->setParent( sheet ) ;
		trigger->setVisible( !hidden ) ;

		auto m = new QVBoxLayout( sheet ) ;

		m->setContentsMargins( 0,0,0,0 ) ;
		m->addWidget( trigger ) ;
	}

	new OverlaySync( sheet,page,trigger ) ;

	g_overlays.push_back( sheet ) ;

	return sheet ;
}

QFrame * overlay( QWidget * page,QWidget * trigger,int width )
{
	auto scrim = new Scrim( page ) ;

	g_overlays.push_back( scrim ) ;

	auto outer = new QVBoxLayout( scrim ) ;

	outer->setContentsMargins( 24,24,24,24 ) ;
	outer->addStretch() ;

	auto row = new QHBoxLayout() ;

	row->addStretch() ;

	auto dialog = new QFrame( scrim ) ;

	dialog->setProperty( "modern","dialog" ) ;
	dialog->setMinimumWidth( qMin( width,420 ) ) ;
	dialog->setMaximumWidth( width ) ;
	dialog->setSizePolicy( QSizePolicy::Expanding,QSizePolicy::Maximum ) ;

	scrim->setDialog( dialog ) ;

	row->addWidget( dialog,100 ) ;
	row->addStretch() ;

	outer->addLayout( row ) ;
	outer->addStretch() ;

	// It used to be an opaque backdrop drawn behind the dialog's widgets
	trigger->setGeometry( 0,0,0,0 ) ;
	trigger->setMaximumSize( 0,0 ) ;

	new DialogSync( scrim,page,trigger ) ;

	return dialog ;
}
}
