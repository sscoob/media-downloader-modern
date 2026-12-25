/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 *
 *  v7.0.0 Ctrl+K Command Palette.
 */

#include "extras.h"
#include "theme.h"
#include "widgets.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPen>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

namespace modern
{
namespace
{
enum PaletteRole
{
	TitleDataRole = Qt::UserRole + 1,
	CategoryDataRole = Qt::UserRole + 2,
	ShortcutDataRole = Qt::UserRole + 3,
	IconDataRole = Qt::UserRole + 4
} ;

class PaletteDelegate : public QStyledItemDelegate
{
public:
	explicit PaletteDelegate( QObject * parent ) : QStyledItemDelegate( parent )
	{
	}

	QSize sizeHint( const QStyleOptionViewItem& option,const QModelIndex& index ) const override
	{
		Q_UNUSED( index ) ;
		return QSize( option.rect.width(),44 ) ;
	}

	void paint( QPainter * painter,const QStyleOptionViewItem& option,const QModelIndex& index ) const override
	{
		painter->save() ;
		painter->setRenderHint( QPainter::Antialiasing,true ) ;

		const Tokens& t = tokens() ;
		const bool selected = option.state & QStyle::State_Selected ;
		const bool hovered = option.state & QStyle::State_MouseOver ;
		const bool rtl = ( option.direction == Qt::RightToLeft ) ;
		const QRect rowRect = option.rect.adjusted( 2,2,-2,-2 ) ;

		if( selected || hovered ){

			painter->setPen( Qt::NoPen ) ;
			painter->setBrush( t.hover ) ;
			painter->drawRoundedRect( rowRect,8,8 ) ;
		}

		if( selected ){

			const int pillW = 3 ;
			const int pillH = qMax( 12,rowRect.height() - 16 ) ;
			const int pillY = rowRect.top() + ( rowRect.height() - pillH ) / 2 ;
			const int pillX = rtl ? ( rowRect.right() - 4 - pillW ) : ( rowRect.left() + 4 ) ;

			painter->setPen( Qt::NoPen ) ;
			painter->setBrush( t.accent ) ;
			painter->drawRoundedRect( QRect( pillX,pillY,pillW,pillH ),1.5,1.5 ) ;
		}

		const QString iconName = index.data( IconDataRole ).toString() ;
		const QString effectiveIcon = iconName.isEmpty() ? QStringLiteral( "command" ) : iconName ;
		const QPixmap pm = pixmap( effectiveIcon,selected ? t.accent : t.muted,18 ) ;

		const int iconSize = 18 ;
		const int iconY = rowRect.top() + ( rowRect.height() - iconSize ) / 2 ;
		const int iconX = rtl ? ( rowRect.right() - 14 - iconSize ) : ( rowRect.left() + 14 ) ;

		if( !pm.isNull() ){

			painter->drawPixmap( iconX,iconY,iconSize,iconSize,pm ) ;
		}

		const QString shortcut = index.data( ShortcutDataRole ).toString() ;
		int badgeSpan = 0 ;

		if( !shortcut.isEmpty() ){

			QFont keyFont = option.font ;
			if( keyFont.pointSizeF() > 0 ){

				keyFont.setPointSizeF( qMax( 8.0,keyFont.pointSizeF() - 1.5 ) ) ;
			}else if( keyFont.pixelSize() > 0 ){

				keyFont.setPixelSize( qMax( 10,keyFont.pixelSize() - 2 ) ) ;
			}
			const QFontMetrics kfm( keyFont,painter->device() ) ;
			const int badgeW = kfm.horizontalAdvance( shortcut ) + 16 ;
			const int badgeH = kfm.height() + 6 ;
			const int badgeY = rowRect.top() + ( rowRect.height() - badgeH ) / 2 ;
			const int badgeX = rtl ? ( rowRect.left() + 10 ) : ( rowRect.right() - 10 - badgeW ) ;
			const QRect badgeRect( badgeX,badgeY,badgeW,badgeH ) ;

			painter->setBrush( t.field ) ;
			painter->setPen( QPen( t.border,1.0 ) ) ;
			painter->drawRoundedRect( badgeRect,5,5 ) ;

			painter->setFont( keyFont ) ;
			painter->setPen( t.muted ) ;
			painter->drawText( badgeRect,Qt::AlignCenter,shortcut ) ;

			badgeSpan = badgeW + 18 ;
		}

		const int textLeft = rtl ? ( rowRect.left() + 12 + badgeSpan ) : ( iconX + iconSize + 12 ) ;
		const int textRight = rtl ? ( iconX - 12 ) : ( rowRect.right() - 12 - badgeSpan ) ;
		const QRect textRect( textLeft,rowRect.top() + 2,qMax( 20,textRight - textLeft ),rowRect.height() - 4 ) ;

		const QString title = index.data( TitleDataRole ).toString() ;
		const QString category = index.data( CategoryDataRole ).toString() ;

		QFont titleFont = option.font ;
		painter->setFont( titleFont ) ;
		const QFontMetrics tfm( titleFont,painter->device() ) ;

		int titleWidth = textRect.width() ;

		if( !category.isEmpty() ){

			QFont catFont = option.font ;
			if( catFont.pointSizeF() > 0 ){

				catFont.setPointSizeF( qMax( 8.0,catFont.pointSizeF() - 1.0 ) ) ;
			}else if( catFont.pixelSize() > 0 ){

				catFont.setPixelSize( qMax( 10,catFont.pixelSize() - 1 ) ) ;
			}
			const QFontMetrics cfm( catFont,painter->device() ) ;
			const int maxCatW = qMax( 40,textRect.width() * 35 / 100 ) ;
			const QString elidedCat = cfm.elidedText( category,Qt::ElideRight,maxCatW ) ;
			const int catW = cfm.horizontalAdvance( elidedCat ) ;

			const QRect catRect = rtl
				? QRect( textRect.left(),textRect.top(),catW,textRect.height() )
				: QRect( textRect.right() - catW,textRect.top(),catW,textRect.height() ) ;

			painter->setFont( catFont ) ;
			painter->setPen( t.muted ) ;
			painter->drawText( catRect,Qt::AlignVCenter | ( rtl ? Qt::AlignLeft : Qt::AlignRight ),elidedCat ) ;

			titleWidth = qMax( 20,textRect.width() - catW - 12 ) ;
		}

		const QString elidedTitle = tfm.elidedText( title,Qt::ElideRight,titleWidth ) ;
		const QRect titleRect = rtl
			? QRect( textRect.right() - titleWidth,textRect.top(),titleWidth,textRect.height() )
			: QRect( textRect.left(),textRect.top(),titleWidth,textRect.height() ) ;

		painter->setFont( titleFont ) ;
		painter->setPen( t.text ) ;
		painter->drawText( titleRect,Qt::AlignVCenter | ( rtl ? Qt::AlignRight : Qt::AlignLeft ),elidedTitle ) ;

		painter->restore() ;
	}
} ;

class SearchKeyFilter : public QObject
{
public:
	SearchKeyFilter( QLineEdit * edit,QTableWidget * table,QPushButton * closeBtn,
			 std::function< void( int ) > invoke,QObject * parent ) :
		QObject( parent ),
		m_edit( edit ),
		m_table( table ),
		m_close( closeBtn ),
		m_invoke( std::move( invoke ) )
	{
		m_edit->installEventFilter( this ) ;
	}

	bool eventFilter( QObject * watched,QEvent * event ) override
	{
		if( !m_edit || !m_table || watched != m_edit || event->type() != QEvent::KeyPress ){

			return false ;
		}

		const auto * ke = static_cast< QKeyEvent * >( event ) ;
		const int key = ke->key() ;

		if( key == Qt::Key_Down || key == Qt::Key_Up ){

			const int count = m_table->rowCount() ;

			if( count > 0 ){

				int row = m_table->currentRow() ;

				if( row < 0 ){

					row = ( key == Qt::Key_Down ) ? 0 : ( count - 1 ) ;
				}else{

					row = ( key == Qt::Key_Down )
						? ( row + 1 ) % count
						: ( row - 1 + count ) % count ;
				}

				m_table->selectRow( row ) ;

				if( auto * item = m_table->item( row,0 ) ){

					m_table->scrollToItem( item,QAbstractItemView::EnsureVisible ) ;
				}
			}

			return true ;
		}

		if( key == Qt::Key_Return || key == Qt::Key_Enter ){

			const int row = m_table->currentRow() ;

			if( row >= 0 && m_invoke ){

				m_invoke( row ) ;
			}

			return true ;
		}

		if( key == Qt::Key_Escape ){

			if( m_close ){

				m_close->click() ;
			}

			return true ;
		}

		return false ;
	}

private:
	QPointer< QLineEdit > m_edit ;
	QPointer< QTableWidget > m_table ;
	QPointer< QPushButton > m_close ;
	std::function< void( int ) > m_invoke ;
} ;

class PaletteSheet : public QObject
{
public:
	explicit PaletteSheet( QWidget * host ) :
		QObject( host ),
		m_host( host )
	{
		m_trigger = new QWidget( host ) ;
		m_trigger->hide() ;

		m_dialog = overlay( host,m_trigger,520 ) ;

		auto * root = new QVBoxLayout( m_dialog ) ;
		root->setContentsMargins( 16,14,16,14 ) ;
		root->setSpacing( 10 ) ;

		auto * searchRow = new QHBoxLayout() ;
		searchRow->setContentsMargins( 4,0,0,0 ) ;
		searchRow->setSpacing( 10 ) ;

		m_searchIcon = new QLabel( m_dialog ) ;
		m_searchIcon->setPixmap( pixmap( QStringLiteral( "search" ),tokens().muted,16 ) ) ;
		searchRow->addWidget( m_searchIcon ) ;

		m_search = new QLineEdit( m_dialog ) ;
		m_search->setPlaceholderText( QObject::tr( "Type a command or page..." ) ) ;
		m_search->setClearButtonEnabled( true ) ;
		m_search->setAccessibleName( m_search->placeholderText() ) ;
		searchRow->addWidget( m_search,1 ) ;

		m_count = new QLabel( m_dialog ) ;
		m_count->setProperty( "modern","pill" ) ;
		m_count->setSizePolicy( QSizePolicy::Maximum,QSizePolicy::Fixed ) ;
		searchRow->addWidget( m_count ) ;

		m_close = new QPushButton( m_dialog ) ;
		setRole( m_close,Role::Icon,QStringLiteral( "x" ) ) ;
		m_close->setToolTip( QObject::tr( "Close" ) ) ;
		QObject::connect( m_close,&QPushButton::clicked,m_trigger,&QWidget::hide ) ;
		searchRow->addWidget( m_close ) ;

		root->addLayout( searchRow ) ;

		m_table = new QTableWidget( m_dialog ) ;
		m_table->setColumnCount( 1 ) ;
		styleTable( m_table,44 ) ;
		m_table->horizontalHeader()->setVisible( false ) ;
		m_table->verticalHeader()->setVisible( false ) ;
		m_table->horizontalHeader()->setSectionResizeMode( 0,QHeaderView::Stretch ) ;
		m_table->setSelectionBehavior( QAbstractItemView::SelectRows ) ;
		m_table->setSelectionMode( QAbstractItemView::SingleSelection ) ;
		m_table->setEditTriggers( QAbstractItemView::NoEditTriggers ) ;
		m_table->setFocusPolicy( Qt::NoFocus ) ;
		m_table->setMouseTracking( true ) ;
		m_table->setMaximumHeight( 340 ) ;
		m_table->setItemDelegate( new PaletteDelegate( m_table ) ) ;
		root->addWidget( m_table ) ;

		m_empty = caption( QObject::tr( "No matching commands" ),m_dialog ) ;
		m_empty->setAlignment( Qt::AlignCenter ) ;
		m_empty->setContentsMargins( 12,24,12,24 ) ;
		m_empty->hide() ;
		root->addWidget( m_empty ) ;

		auto * divider = new QFrame( m_dialog ) ;
		divider->setFrameShape( QFrame::HLine ) ;
		divider->setFixedHeight( 1 ) ;
		divider->setProperty( "modern","line" ) ;
		root->addWidget( divider ) ;

		auto * footer = new QHBoxLayout() ;
		footer->setContentsMargins( 4,2,4,0 ) ;
		footer->setSpacing( 14 ) ;

		auto addHint = [ this,footer ]( const QString& keyText,const QString& labelText ){

			auto * keyLbl = new QLabel( keyText,m_dialog ) ;
			keyLbl->setProperty( "modern","pill" ) ;
			auto * txtLbl = caption( labelText,m_dialog ) ;
			auto * pair = new QHBoxLayout() ;
			pair->setSpacing( 6 ) ;
			pair->addWidget( keyLbl ) ;
			pair->addWidget( txtLbl ) ;
			footer->addLayout( pair ) ;
			return txtLbl ;
		} ;

		m_hintNav = addHint( QStringLiteral( "↑↓" ),QObject::tr( "Navigate" ) ) ;
		m_hintRun = addHint( QStringLiteral( "Enter" ),QObject::tr( "Run" ) ) ;
		m_hintClose = addHint( QStringLiteral( "Esc" ),QObject::tr( "Close" ) ) ;
		footer->addStretch( 1 ) ;
		root->addLayout( footer ) ;

		closeOnEscape( m_dialog,m_close ) ;

		QObject::connect( m_search,&QLineEdit::textChanged,this,[ this ](){

			populate() ;
		} ) ;

		QObject::connect( m_table,&QTableWidget::cellClicked,this,[ this ]( int row,int ){

			invokeRow( row ) ;
		} ) ;

		new SearchKeyFilter( m_search,m_table,m_close,[ this ]( int row ){

			invokeRow( row ) ;
		},m_dialog ) ;

		new Watch( m_dialog,{ QEvent::LanguageChange },[ this ](){

			m_search->setPlaceholderText( QObject::tr( "Type a command or page..." ) ) ;
			m_close->setToolTip( QObject::tr( "Close" ) ) ;
			m_empty->setText( QObject::tr( "No matching commands" ) ) ;
			if( m_hintNav ){ m_hintNav->setText( QObject::tr( "Navigate" ) ) ; }
			if( m_hintRun ){ m_hintRun->setText( QObject::tr( "Run" ) ) ; }
			if( m_hintClose ){ m_hintClose->setText( QObject::tr( "Close" ) ) ; }
		} ) ;

		onThemeChanged( m_dialog,[ this ](){

			m_searchIcon->setPixmap( pixmap( QStringLiteral( "search" ),tokens().muted,16 ) ) ;
			m_table->viewport()->update() ;
		} ) ;
	}

	void setCommands( const QList< PaletteCommand >& commands )
	{
		m_commands = commands ;
	}

	bool isOpen() const
	{
		return m_trigger && !m_trigger->isHidden() ;
	}

	void toggleOrShow()
	{
		if( !m_trigger->isHidden() ){

			m_trigger->hide() ;
			return ;
		}

		const QSignalBlocker block( m_search ) ;
		m_search->clear() ;
		populate() ;
		m_trigger->show() ;
	}

private:
	void populate()
	{
		const auto terms = m_search->text().simplified().split( QLatin1Char( ' ' ),Qt::SkipEmptyParts ) ;

		m_filtered.clear() ;

		for( const PaletteCommand& cmd : m_commands ){

			if( cmd.enabled && !cmd.enabled() ){

				continue ;
			}

			if( !terms.isEmpty() ){

				const QString haystack = cmd.title + QLatin1Char( ' ' ) + cmd.category + QLatin1Char( ' ' ) + cmd.shortcut ;
				bool matchesAll = true ;

				for( const QString& term : terms ){

					if( !haystack.contains( term,Qt::CaseInsensitive ) ){

						matchesAll = false ;
						break ;
					}
				}

				if( !matchesAll ){

					continue ;
				}
			}

			m_filtered.append( cmd ) ;
		}

		m_table->setRowCount( m_filtered.size() ) ;

		for( int i = 0 ; i < m_filtered.size() ; ++i ){

			const PaletteCommand& cmd = m_filtered[ i ] ;
			auto * item = m_table->item( i,0 ) ;
			if( !item ){

				item = new QTableWidgetItem() ;
				m_table->setItem( i,0,item ) ;
			}
			item->setData( Qt::AccessibleTextRole,cmd.title ) ;
			item->setToolTip( cmd.title ) ;
			item->setData( TitleDataRole,cmd.title ) ;
			item->setData( CategoryDataRole,cmd.category ) ;
			item->setData( ShortcutDataRole,cmd.shortcut ) ;
			item->setData( IconDataRole,cmd.iconName ) ;
		}

		if( m_count ){

			m_count->setText( QString::number( m_filtered.size() ) ) ;
		}

		if( m_filtered.isEmpty() ){

			m_table->hide() ;
			m_empty->show() ;
		}else{

			m_empty->hide() ;
			m_table->show() ;
			m_table->selectRow( 0 ) ;
			m_table->scrollToTop() ;
		}
	}

	void invokeRow( int row )
	{
		if( row < 0 || row >= m_filtered.size() ){

			return ;
		}

		const auto fn = m_filtered[ row ].run ;
		m_trigger->hide() ;

		if( fn ){

			QTimer::singleShot( 0,m_host,[ fn ](){

				fn() ;
			} ) ;
		}
	}

	QWidget * m_host ;
	QWidget * m_trigger ;
	QFrame * m_dialog ;
	QLabel * m_searchIcon ;
	QLineEdit * m_search ;
	QLabel * m_count = nullptr ;
	QPushButton * m_close ;
	QTableWidget * m_table ;
	QLabel * m_empty ;
	QLabel * m_hintNav = nullptr ;
	QLabel * m_hintRun = nullptr ;
	QLabel * m_hintClose = nullptr ;
	QList< PaletteCommand > m_commands ;
	QList< PaletteCommand > m_filtered ;
} ;

QHash< QWidget *,PaletteSheet * >& paletteSheets()
{
	static QHash< QWidget *,PaletteSheet * > map ;
	return map ;
}
}

void openCommandPalette( QWidget * host,const QList< PaletteCommand >& commands )
{
	if( !host ){

		return ;
	}

	QWidget * overlayHost = host->window() ? host->window() : host ;
	auto& sheets = paletteSheets() ;
	PaletteSheet * sheet = sheets.value( overlayHost,nullptr ) ;

	if( !sheet ){

		sheet = new PaletteSheet( overlayHost ) ;
		sheets.insert( overlayHost,sheet ) ;
		QObject::connect( overlayHost,&QObject::destroyed,[ overlayHost ](){

			paletteSheets().remove( overlayHost ) ;
		} ) ;
	}

	if( !commands.isEmpty() ){

		sheet->setCommands( commands ) ;

	}

	if( !host->isVisible() ){

		return ;
	}

	sheet->toggleOrShow() ;
}

bool isCommandPaletteOpen( QWidget * host )
{
	if( !host ){

		return false ;
	}

	QWidget * overlayHost = host->window() ? host->window() : host ;
	auto * sheet = paletteSheets().value( overlayHost,nullptr ) ;
	return sheet && sheet->isOpen() ;
}
}
