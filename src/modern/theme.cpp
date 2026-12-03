/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 */

#include "theme.h"

#include <QComboBox>
#include <QEvent>
#include <QFile>
#include <QGuiApplication>
#include <QGraphicsDropShadowEffect>
#include <QHeaderView>
#include <QImageReader>
#include <QBuffer>
#include <QPainter>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QVector>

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
		t.accent      = QColor( 0xFF,0x5C,0x28 ) ;
		t.accentHover = QColor( 0xFF,0x75,0x47 ) ;
		t.accentText  = QColor( 0x12,0x0A,0x06 ) ;
		t.success     = QColor( 0x3D,0xD6,0x8C ) ;
		t.danger      = QColor( 0xFF,0x6B,0x6B ) ;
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
		t.accent      = QColor( 0xFF,0x5C,0x28 ) ;
		t.accentHover = QColor( 0xF0,0x4C,0x17 ) ;
		t.accentText  = QColor( 0x12,0x0A,0x06 ) ;
		t.success     = QColor( 0x17,0x7F,0x4B ) ;
		t.danger      = QColor( 0xC9,0x2A,0x2A ) ;
		return t ;
	}

	QColor mix( const QColor& a,const QColor& b,qreal t )
	{
		return QColor::fromRgbF( a.redF() + ( b.redF() - a.redF() ) * t,
					 a.greenF() + ( b.greenF() - a.greenF() ) * t,
					 a.blueF() + ( b.blueF() - a.blueF() ) * t ) ;
	}

	// User made theme files only know about a QPalette, everything else is mixed from it.
	Tokens fromPalette( const QPalette& p )
	{
		const auto window = p.color( QPalette::Window ) ;
		const auto text   = p.color( QPalette::WindowText ) ;

		auto t = window.lightness() < text.lightness() ? darkTokens() : lightTokens() ;

		t.window  = window ;
		t.text    = text ;
		t.sidebar = mix( window,text,0.03 ) ;
		t.surface = mix( window,text,0.05 ) ;
		t.field   = p.color( QPalette::Base ) == window ? mix( window,text,0.08 ) : p.color( QPalette::Base ) ;
		t.hover   = mix( window,text,0.13 ) ;
		t.border  = mix( window,text,0.17 ) ;
		t.muted   = mix( window,text,0.65 ) ;
		t.accent  = p.color( QPalette::Highlight ) ;

		t.accentHover = t.accent.lighter( 115 ) ;
		t.accentText  = p.color( QPalette::HighlightedText ) ;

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

		auto disabled = mix( t.window,t.muted,0.6 ) ;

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
		p.setColor( QPalette::Link,t.accent ) ;
		p.setColor( QPalette::Highlight,t.accent ) ;
		p.setColor( QPalette::HighlightedText,t.accentText ) ;
		p.setColor( QPalette::PlaceholderText,t.muted ) ;
		p.setColor( QPalette::Disabled,QPalette::Text,disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::WindowText,disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::ButtonText,disabled ) ;
		p.setColor( QPalette::Disabled,QPalette::HighlightedText,disabled ) ;

		app.setPalette( p ) ;
	}

	QString styleSheet( const Tokens& t )
	{
		QString s = R"(
* { outline: 0; }
QMainWindow, QWidget#centralWidget, logWindow { background: @window; }
QToolTip { color: @text; background: @surface; border: 1px solid @border; padding: 6px 8px; }

QTabWidget::pane { border: 0; background: transparent; }

QFrame[modern="sidebar"] { background: @sidebar; border: 0; border-right: 1px solid @border; }
QFrame[modern="card"] { background: @surface; border: 1px solid @border; border-radius: 14px; }
QFrame[modern="dialog"] { background: @surface; border: 1px solid @border; border-radius: 18px; }
QFrame[modern="scrim"] { background: rgba(0,0,0,150); border: 0; }
QFrame[modern="sheet"] { background: @window; border: 0; }
QFrame[modern="field"] { background: @field; border: 1px solid @border; border-radius: 14px; }
QFrame[modern="field"][focus="true"] { border: 1px solid @accent; }
QFrame[modern="line"] { background: @border; border: 0; max-height: 1px; min-height: 1px; }

QLabel { background: transparent; border: 0; color: @text; }
QLabel:disabled { color: @disabled; }
QLabel[modern="heading"] { font-size: 24px; font-weight: 600; }
QLabel[modern="brand"] { font-size: 14px; font-weight: 600; }
QLabel[modern="section"] { font-size: 15px; font-weight: 600; }
QLabel[modern="caption"] { color: @muted; }
QLabel[modern="error"] { color: @danger; }

QLineEdit, QComboBox, QPlainTextEdit, QTextEdit {
	background: @field; color: @text; border: 1px solid @border; border-radius: 10px;
	selection-background-color: @accent; selection-color: @accentText;
}
QLineEdit { padding: 0 12px; min-height: 36px; }
QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border: 1px solid @accent; }
QLineEdit:disabled, QComboBox:disabled { color: @disabled; }
QLineEdit[modern="bare"] { background: transparent; border: 0; padding: 0 4px; font-size: 15px; min-height: 44px; }
QPlainTextEdit, QTextEdit { padding: 10px; }
QPlainTextEdit[modern="log"] { background: @surface; border: 1px solid @border; border-radius: 14px; color: @muted; }
QTextBrowser { background: transparent; border: 0; }

QComboBox { padding: 0 12px; min-height: 36px; }
QComboBox::drop-down { border: 0; width: 30px; }
QComboBox::down-arrow { image: url(:/modern/chevron-ui.svg); width: 16px; height: 16px; }
QComboBox QAbstractItemView { background: @surface; border: 1px solid @border; border-radius: 10px; padding: 4px;
	selection-background-color: @hover; selection-color: @text; }
QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 8px; border-radius: 7px; }

QPushButton { background: @field; color: @text; border: 1px solid @border; border-radius: 10px; padding: 0 16px; min-height: 36px; }
QPushButton:hover { background: @hover; }
QPushButton:pressed { background: @border; }
QPushButton:focus { border: 1px solid @accent; }
QPushButton:disabled { color: @disabled; }
QPushButton[modern="primary"] { background: @accent; color: @accentText; border: 1px solid @accent; font-weight: 600; padding: 0 20px; }
QPushButton[modern="primary"]:hover { background: @accentHover; border-color: @accentHover; }
QPushButton[modern="primary"]:focus { border: 2px solid @text; }
QPushButton[modern="primary"]:disabled { background: @field; color: @disabled; border: 1px solid @border; }
QPushButton[modern="danger"] { color: @danger; }
QPushButton[modern="ghost"] { background: transparent; border: 1px solid transparent; color: @muted; padding: 0 10px; }
QPushButton[modern="ghost"]:hover { background: @hover; color: @text; }
QPushButton[modern="ghost"]:checked { background: @hover; color: @text; }
QPushButton[modern="ghost"]:focus { border: 1px solid @accent; }
QPushButton[modern="ghost"]:disabled { color: @disabled; }
QPushButton[modern="icon"] { background: transparent; border: 1px solid transparent; padding: 0; min-width: 36px; max-width: 36px; }
QPushButton[modern="icon"]:hover { background: @hover; }
QPushButton[modern="icon"]:focus { border: 1px solid @accent; }
QPushButton[modern="chip"] { background: transparent; border: 1px solid @border; border-radius: 17px; min-height: 32px; padding: 0 14px; color: @muted; }
QPushButton[modern="chip"]:hover { background: @hover; color: @text; }
QPushButton[modern="chip"]:checked { background: @text; color: @window; border-color: @text; font-weight: 600; }
QPushButton[modern="chip"]:focus { border: 1px solid @accent; }
QPushButton[modern="chip"]:disabled { color: @disabled; }
QPushButton[modern="nav"] { background: transparent; border: 1px solid transparent; border-radius: 10px; min-height: 40px; padding: 0 12px; text-align: left; color: @muted; }
QPushButton[modern="nav"]:hover { background: @hover; color: @text; }
QPushButton[modern="nav"]:checked { background: @hover; color: @text; font-weight: 600; }
QPushButton[modern="nav"]:focus { border: 1px solid @accent; }
QPushButton[modern="nav"][compact="true"] { padding: 0; text-align: center; }
QPushButton::menu-indicator { image: url(:/modern/chevron-ui.svg); width: 14px; height: 14px; subcontrol-position: right center; subcontrol-origin: padding; right: 10px; }
QPushButton[modern="chip"]::menu-indicator { right: 10px; }
QPushButton[hasMenu="true"] { padding-right: 30px; }

QCheckBox, QRadioButton { background: transparent; spacing: 10px; min-height: 28px; color: @text; }
QCheckBox:disabled, QRadioButton:disabled { color: @disabled; }
QCheckBox::indicator { width: 38px; height: 22px; }
QCheckBox::indicator:unchecked { image: url(:/modern/toggle-off.svg); }
QCheckBox::indicator:checked { image: url(:/modern/toggle-on.svg); }
QCheckBox:focus, QRadioButton:focus { color: @accent; }
QRadioButton::indicator { width: 8px; height: 8px; border-radius: 10px; border: 6px solid @border; background: @field; }
QRadioButton::indicator:checked { border: 6px solid @accent; background: @accentText; }

QTableView, QTableWidget { background: transparent; border: 0; gridline-color: transparent; color: @text; selection-background-color: @hover; selection-color: @text; }
QTableView::item { padding: 0 10px; border: 0; border-bottom: 1px solid @border; }
QTableView::item:selected { background: @hover; color: @text; }
QTableView[modern="cards"] { selection-background-color: transparent; }
QTableView[modern="cards"]::item, QTableView[modern="cards"]::item:selected { background: transparent; border: 0; }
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
		struct { const char * name ; QColor color ; } const all[] = {
			// longer names first: "@accent" is a prefix of "@accentHover"
			{ "@accentHover",t.accentHover },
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
			{ "@disabled",mix( t.window,t.muted,0.6 ) } } ;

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

	void apply( const Relabel& e )
	{
		if( e.widget && textOf( e.widget ) == e.english ){

			if( auto a = qobject_cast< QAbstractButton * >( e.widget.data() ) ){

				a->setText( e.better ) ;

			}else if( auto b = qobject_cast< QLabel * >( e.widget.data() ) ){

				b->setText( e.better ) ;
			}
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
			this->sync() ;
		}
		bool eventFilter( QObject * o,QEvent * e ) override
		{
			if( o == m_page && e->type() == QEvent::Resize ){

				m_sheet->setGeometry( m_page->rect() ) ;

			}else if( o == m_trigger ){

				// ShowToParent and HideToParent fire even while the page itself is hidden
				if( e->type() == QEvent::ShowToParent || e->type() == QEvent::HideToParent ){

					this->sync() ;
				}
			}

			return false ;
		}
	private:
		void sync()
		{
			auto visible = !m_trigger->isHidden() ;

			m_sheet->setGeometry( m_page->rect() ) ;
			m_sheet->setVisible( visible ) ;

			if( visible ){

				m_sheet->raise() ;
			}
		}
		QFrame * m_sheet ;
		QWidget * m_page ;
		QWidget * m_trigger ;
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

		g_tokens = darkTokens() ;
		g_tokens.window  = Qt::black ;
		g_tokens.sidebar = Qt::black ;
	}else{
		g_tokens = fromPalette( app.palette() ) ;
	}

	setPalette( app,g_tokens ) ;

	auto font = app.font() ;

	if( font.pointSizeF() < 9.75 ){

		font.setPointSizeF( 9.75 ) ;
	}

	app.setFont( font ) ;

	app.setStyleSheet( styleSheet( g_tokens ) + toolTip ) ;
}

QPixmap pixmap( const QString& name,const QColor& color,int size )
{
	QFile f( ":/modern/" + name + ".svg" ) ;

	if( !f.open( QIODevice::ReadOnly ) ){

		return {} ;
	}

	auto data = f.readAll().replace( "currentColor",color.name().toUtf8() ) ;

	// Rendered large enough for every common display scale
	auto scale = qApp ? qMax( 1.0,qApp->devicePixelRatio() ) : 1.0 ;

	QBuffer buffer( &data ) ;

	buffer.open( QIODevice::ReadOnly ) ;

	QImageReader reader( &buffer,"svg" ) ;

	reader.setScaledSize( QSize( qRound( size * scale ),qRound( size * scale ) ) ) ;

	auto m = QPixmap::fromImage( reader.read() ) ;

	m.setDevicePixelRatio( scale ) ;

	return m ;
}

QIcon icon( const QString& name,const QColor& color )
{
	auto normal = color.isValid() ? color : g_tokens.text ;

	QIcon m ;

	for( int size : { 16,18,20,24,32,48 } ){

		m.addPixmap( pixmap( name,normal,size ),QIcon::Normal ) ;
		m.addPixmap( pixmap( name,mix( g_tokens.window,g_tokens.muted,0.6 ),size ),QIcon::Disabled ) ;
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
	m.addPixmap( add( pixmap( name,mix( g_tokens.window,g_tokens.muted,0.6 ),18 ) ),QIcon::Disabled ) ;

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

	if( !iconName.isEmpty() ){

		auto c = g_tokens.text ;

		if( role == Role::Primary ){

			c = g_tokens.accentText ;

		}else if( role == Role::Danger ){

			c = g_tokens.danger ;

		}else if( role == Role::Ghost || role == Role::Icon ){

			c = g_tokens.muted ;
		}

		w->setIcon( onlyIcon ? icon( iconName,c ) : spacedIcon( iconName,c ) ) ;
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
	return label( text,parent,"heading" ) ;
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

	m->setContentsMargins( 32,28,32,24 ) ;
	m->setSpacing( 14 ) ;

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
	for( const auto& it : g_relabels ){

		apply( it ) ;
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

	return sheet ;
}

QFrame * overlay( QWidget * page,QWidget * trigger,int width )
{
	auto scrim = new QFrame( page ) ;

	scrim->setProperty( "modern","scrim" ) ;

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

	row->addWidget( dialog,100 ) ;
	row->addStretch() ;

	outer->addLayout( row ) ;
	outer->addStretch() ;

	// It used to be an opaque backdrop drawn behind the dialog's widgets
	trigger->setGeometry( 0,0,0,0 ) ;
	trigger->setMaximumSize( 0,0 ) ;

	new OverlaySync( scrim,page,trigger ) ;

	return dialog ;
}
}
