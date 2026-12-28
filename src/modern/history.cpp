/*
 *  Media Downloader Modern: presentation layer on top of Media Downloader.
 *  Licensed under GPLv2+, same as the rest of the project.
 *
 *  v7.0.0 download history persistence and Recent Downloads Drawer (Ctrl+H).
 */

#include "extras.h"
#include "textparse.h"
#include "theme.h"
#include "widgets.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSaveFile>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

namespace modern
{
namespace
{
constexpr int MaxHistoryEntries = 150 ;

std::function< QString() > g_dataPath ;
std::function< bool() > g_enabled ;
QList< HistoryEntry > g_entries ;
bool g_loaded = false ;

struct HistoryListener
{
	QPointer< QObject > owner ;
	std::function< void() > callback ;
} ;

QList< HistoryListener > g_historyListeners ;

void notifyHistoryChanged()
{
	for( int i = g_historyListeners.size() - 1 ; i >= 0 ; --i ){

		if( !g_historyListeners[ i ].owner ){

			g_historyListeners.removeAt( i ) ;
			continue ;
		}

		const auto cb = g_historyListeners[ i ].callback ;
		if( cb ){

			cb() ;
		}
	}
}

QString historyFilePath()
{
	if( !g_dataPath ){

		return {} ;
	}

	const QString dir = g_dataPath().trimmed() ;

	if( dir.isEmpty() ){

		return {} ;
	}

	return QDir( dir ).filePath( QStringLiteral( "modernHistory.json" ) ) ;
}

bool isHistoryEnabled()
{
	return !g_enabled || g_enabled() ;
}

void saveHistory()
{
	const QString filePath = historyFilePath() ;

	if( filePath.isEmpty() ){

		return ;
	}

	QFileInfo( filePath ).dir().mkpath( QStringLiteral( "." ) ) ;

	QJsonArray arr ;

	for( const HistoryEntry& e : g_entries ){

		QJsonObject obj ;
		obj.insert( QStringLiteral( "title" ),e.title ) ;
		obj.insert( QStringLiteral( "url" ),e.url ) ;
		obj.insert( QStringLiteral( "filePath" ),e.filePath ) ;
		obj.insert( QStringLiteral( "engine" ),e.engine ) ;
		obj.insert( QStringLiteral( "timestamp" ),static_cast< qint64 >( e.timestamp ) ) ;
		obj.insert( QStringLiteral( "sizeBytes" ),static_cast< qint64 >( e.sizeBytes ) ) ;
		arr.append( obj ) ;
	}

	const QByteArray json = QJsonDocument( arr ).toJson( QJsonDocument::Indented ) ;
	QSaveFile out( filePath ) ;

	if( !out.open( QIODevice::WriteOnly ) ){

		return ;
	}

	if( out.write( json ) != json.size() ){

		out.cancelWriting() ;
		return ;
	}

	out.commit() ;
}

void ensureLoaded()
{
	if( g_loaded ){

		return ;
	}

	g_loaded = true ;
	g_entries.clear() ;

	const QString filePath = historyFilePath() ;

	if( filePath.isEmpty() ){

		return ;
	}

	QFile f( filePath ) ;

	if( !f.exists() || !f.open( QIODevice::ReadOnly ) ){

		return ;
	}

	const QJsonDocument doc = QJsonDocument::fromJson( f.readAll() ) ;

	if( !doc.isArray() ){

		return ;
	}

	const QJsonArray arr = doc.array() ;

	for( const QJsonValue& val : arr ){

		if( !val.isObject() ){

			continue ;
		}

		const QJsonObject obj = val.toObject() ;
		HistoryEntry e ;
		e.title = obj.value( QStringLiteral( "title" ) ).toString().trimmed() ;
		e.url = obj.value( QStringLiteral( "url" ) ).toString().trimmed() ;
		e.filePath = obj.value( QStringLiteral( "filePath" ) ).toString().trimmed() ;
		e.engine = obj.value( QStringLiteral( "engine" ) ).toString().trimmed() ;
		e.timestamp = obj.value( QStringLiteral( "timestamp" ) ).toVariant().toLongLong() ;
		e.sizeBytes = obj.value( QStringLiteral( "sizeBytes" ) ).toVariant().toLongLong() ;

		if( e.title.isEmpty() && e.url.isEmpty() ){

			continue ;
		}

		g_entries.append( e ) ;

		if( g_entries.size() >= MaxHistoryEntries ){

			break ;
		}
	}
}

void applyMutedColor( QLabel * label )
{
	if( !label ){

		return ;
	}

	QPalette pal = label->palette() ;
	pal.setColor( QPalette::WindowText,tokens().muted ) ;
	label->setPalette( pal ) ;
}

void applyTextColor( QLabel * label )
{
	if( !label ){

		return ;
	}

	QPalette pal = label->palette() ;
	pal.setColor( QPalette::WindowText,tokens().text ) ;
	label->setPalette( pal ) ;
}

class HistorySheet : public QObject
{
public:
	explicit HistorySheet( QWidget * host ) :
		QObject( host )
	{
		m_trigger = new QWidget( host ) ;
		m_trigger->hide() ;

		m_dialog = overlay( host,m_trigger,560 ) ;

		auto * root = new QVBoxLayout( m_dialog ) ;
		root->setContentsMargins( 22,20,22,20 ) ;
		root->setSpacing( 12 ) ;

		m_title = new QLabel( QObject::tr( "Recent downloads" ),m_dialog ) ;
		m_title->setProperty( "modern","section" ) ;
		root->addWidget( m_title ) ;

		m_search = new QLineEdit( m_dialog ) ;
		m_search->setPlaceholderText( QObject::tr( "Search recent downloads" ) ) ;
		m_search->setClearButtonEnabled( true ) ;
		m_search->setAccessibleName( m_search->placeholderText() ) ;
		root->addWidget( m_search ) ;

		m_scroll = new QScrollArea( m_dialog ) ;
		m_scroll->setWidgetResizable( true ) ;
		m_scroll->setFrameShape( QFrame::NoFrame ) ;
		m_scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff ) ;
		m_scroll->setMaximumHeight( 340 ) ;

		m_listHost = new QWidget( m_scroll ) ;
		m_listLayout = new QVBoxLayout( m_listHost ) ;
		m_listLayout->setContentsMargins( 0,2,0,2 ) ;
		m_listLayout->setSpacing( 6 ) ;
		m_scroll->setWidget( m_listHost ) ;
		root->addWidget( m_scroll ) ;

		m_empty = caption( QObject::tr( "No recent downloads yet" ),m_dialog ) ;
		m_empty->setAlignment( Qt::AlignCenter ) ;
		m_empty->setContentsMargins( 12,28,12,28 ) ;
		m_empty->hide() ;
		root->addWidget( m_empty ) ;

		auto * footer = new QHBoxLayout() ;
		footer->setContentsMargins( 0,4,0,0 ) ;
		footer->setSpacing( 8 ) ;

		m_clearBtn = new QPushButton( QObject::tr( "Clear history" ),m_dialog ) ;
		setRole( m_clearBtn,Role::Danger ) ;
		footer->addWidget( m_clearBtn ) ;

		footer->addStretch() ;

		m_closeBtn = new QPushButton( QObject::tr( "Close" ),m_dialog ) ;
		setRole( m_closeBtn,Role::Secondary ) ;
		footer->addWidget( m_closeBtn ) ;

		root->addLayout( footer ) ;

		closeOnEscape( m_dialog,m_closeBtn ) ;

		QObject::connect( m_closeBtn,&QPushButton::clicked,m_trigger,&QWidget::hide ) ;

		QObject::connect( m_clearBtn,&QPushButton::clicked,this,[ this ](){

			g_entries.clear() ;
			saveHistory() ;
			notifyHistoryChanged() ;
			populate() ;
		} ) ;

		QObject::connect( m_search,&QLineEdit::textChanged,this,[ this ](){

			filterRows() ;
		} ) ;

		new Watch( m_dialog,{ QEvent::LanguageChange },[ this ](){

			retranslateUi() ;
		} ) ;

		onThemeChanged( m_dialog,[ this ](){

			if( !m_trigger->isHidden() ){

				populate() ;
			}
		} ) ;
	}

	void toggleOrShow()
	{
		if( !m_trigger->isHidden() ){

			m_trigger->hide() ;
			return ;
		}

		ensureLoaded() ;
		const QSignalBlocker block( m_search ) ;
		m_search->clear() ;
		populate() ;
		m_trigger->show() ;
	}

private:
	void retranslateUi()
	{
		m_title->setText( QObject::tr( "Recent downloads" ) ) ;
		m_search->setPlaceholderText( QObject::tr( "Search recent downloads" ) ) ;
		m_clearBtn->setText( QObject::tr( "Clear history" ) ) ;
		m_closeBtn->setText( QObject::tr( "Close" ) ) ;
		populate() ;
	}

	void clearRows()
	{
		while( QLayoutItem * child = m_listLayout->takeAt( 0 ) ){

			if( QWidget * w = child->widget() ){

				w->hide() ;
				w->deleteLater() ;
			}

			delete child ;
		}
	}

	void filterRows()
	{
		const auto terms = m_search->text().simplified().split( QLatin1Char( ' ' ),Qt::SkipEmptyParts ) ;
		bool any = false ;
		for( int i = 0 ; i < m_listLayout->count() ; ++i ){

			auto row = m_listLayout->itemAt( i )->widget() ;
			if( !row ){

				continue ;
			}

			const auto text = row->property( "searchText" ).toString() ;
			bool match = true ;
			for( const auto& term : terms ){

				if( !text.contains( term,Qt::CaseInsensitive ) ){

					match = false ;
					break ;
				}
			}

			row->setVisible( match ) ;
			any |= match ;
		}

		// Clearing always removes the whole history, never just the matches.
		m_clearBtn->setEnabled( !g_entries.isEmpty() && terms.isEmpty() ) ;
		if( !any ){

			m_scroll->hide() ;
			m_empty->setText( g_entries.isEmpty()
					  ? QObject::tr( "No recent downloads yet" )
					  : QObject::tr( "No matching downloads" ) ) ;
			applyMutedColor( m_empty ) ;
			m_empty->show() ;
			return ;
		}

		m_empty->hide() ;
		m_scroll->show() ;
	}
	void populate()
	{
		clearRows() ;
		for( const HistoryEntry& e : g_entries ){

			auto * row = card( m_listHost ) ;
			row->setProperty( "searchText",QStringList{ e.title,e.url,e.engine,e.filePath }.join( ' ' ) ) ;
			auto * rowLayout = new QHBoxLayout( row ) ;
			rowLayout->setContentsMargins( 12,10,10,10 ) ;
			rowLayout->setSpacing( 10 ) ;

			auto * textCol = new QVBoxLayout() ;
			textCol->setContentsMargins( 0,0,0,0 ) ;
			textCol->setSpacing( 3 ) ;

			QString rawTitle = e.title.trimmed() ;

			if( rawTitle.isEmpty() && !e.filePath.isEmpty() ){

				rawTitle = QFileInfo( e.filePath ).fileName() ;
			}

			if( rawTitle.isEmpty() ){

				rawTitle = formatShortUrl( e.url ) ;
			}

			auto * titleLbl = new QLabel( row ) ;
			titleLbl->setTextFormat( Qt::PlainText ) ;
			QFont titleFont = titleLbl->font() ;
			titleFont.setWeight( QFont::Medium ) ;
			titleLbl->setFont( titleFont ) ;
			const QString elidedTitle = QFontMetrics( titleFont ).elidedText( rawTitle,Qt::ElideRight,330 ) ;
			titleLbl->setText( elidedTitle ) ;
			if( elidedTitle != rawTitle ){

				titleLbl->setToolTip( rawTitle.toHtmlEscaped() ) ;
			}
			applyTextColor( titleLbl ) ;
			textCol->addWidget( titleLbl ) ;

			QStringList metaParts ;

			if( !e.url.isEmpty() ){

				metaParts.append( formatShortUrl( e.url ) ) ;
			}

			if( !e.engine.isEmpty() ){

				metaParts.append( e.engine ) ;
			}

			if( e.sizeBytes > 0 ){

				metaParts.append( formatByteSize( e.sizeBytes ) ) ;
			}

			if( e.timestamp > 0 ){

				metaParts.append( formatShortDate( e.timestamp ) ) ;
			}

			if( !metaParts.isEmpty() ){

				const QString meta = metaParts.join( QString::fromUtf8( " \xc2\xb7 " ) ) ;
				auto * subLbl = new QLabel( row ) ;
				subLbl->setTextFormat( Qt::PlainText ) ;
				QFont subFont = subLbl->font() ;
				if( subFont.pointSizeF() > 0 ){

					subFont.setPointSizeF( qMax( 8.0,subFont.pointSizeF() - 1.5 ) ) ;
				}else if( subFont.pixelSize() > 0 ){

					subFont.setPixelSize( qMax( 10,subFont.pixelSize() - 2 ) ) ;
				}
				subLbl->setFont( subFont ) ;
				subLbl->setText( QFontMetrics( subFont ).elidedText( meta,Qt::ElideRight,330 ) ) ;
				applyMutedColor( subLbl ) ;
				textCol->addWidget( subLbl ) ;
			}

			rowLayout->addLayout( textCol,1 ) ;

			const bool fileExists = !e.filePath.isEmpty() && QFileInfo::exists( e.filePath ) ;

			if( fileExists ){

				const QString filePath = e.filePath ;

				auto * openBtn = new QPushButton( row ) ;
				setRole( openBtn,Role::Icon,QStringLiteral( "play" ) ) ;
				openBtn->setToolTip( QObject::tr( "Open file" ) ) ;
				QObject::connect( openBtn,&QPushButton::clicked,this,[ filePath ](){

					QDesktopServices::openUrl( QUrl::fromLocalFile( filePath ) ) ;
				} ) ;
				rowLayout->addWidget( openBtn ) ;

				auto * revealBtn = new QPushButton( row ) ;
				setRole( revealBtn,Role::Icon,QStringLiteral( "folder-open" ) ) ;
				revealBtn->setToolTip( QObject::tr( "Show in folder" ) ) ;
				QObject::connect( revealBtn,&QPushButton::clicked,this,[ filePath ](){

					revealInExplorer( filePath ) ;
				} ) ;
				rowLayout->addWidget( revealBtn ) ;
			}

			if( !e.url.isEmpty() ){

				const QString url = e.url ;

				auto * copyBtn = new QPushButton( row ) ;
				setRole( copyBtn,Role::Icon,QStringLiteral( "copy" ) ) ;
				copyBtn->setToolTip( QObject::tr( "Copy link" ) ) ;
				QObject::connect( copyBtn,&QPushButton::clicked,this,[ url ](){

					if( auto * cb = QApplication::clipboard() ){

						cb->setText( url ) ;
					}

					toast( QObject::tr( "Link copied" ) ) ;
				} ) ;
				rowLayout->addWidget( copyBtn ) ;
			}

			m_listLayout->addWidget( row ) ;
		}

		m_listLayout->addStretch() ;
		filterRows() ;
	}

public:
	bool isOpen() const
	{
		return m_trigger && !m_trigger->isHidden() ;
	}

private:
	QWidget * m_trigger ;
	QFrame * m_dialog ;
	QLabel * m_title ;
	QLineEdit * m_search ;
	QScrollArea * m_scroll ;
	QWidget * m_listHost ;
	QVBoxLayout * m_listLayout ;
	QLabel * m_empty ;
	QPushButton * m_clearBtn ;
	QPushButton * m_closeBtn ;
} ;

QHash< QWidget *,HistorySheet * >& historySheets()
{
	static QHash< QWidget *,HistorySheet * > map ;
	return map ;
}
}

void setHistoryConfig( std::function< QString() > dataPath,std::function< bool() > enabled )
{
	g_dataPath = std::move( dataPath ) ;
	g_enabled = std::move( enabled ) ;
	g_loaded = false ;
	ensureLoaded() ;
}

void recordDownload( const HistoryEntry& entry )
{
	if( !isHistoryEnabled() ){

		return ;
	}

	ensureLoaded() ;

	HistoryEntry item = entry ;
	item.title = item.title.trimmed() ;
	item.url = item.url.trimmed() ;
	item.filePath = item.filePath.trimmed() ;
	item.engine = item.engine.trimmed() ;

	if( item.title.isEmpty() && !item.filePath.isEmpty() ){

		item.title = QFileInfo( item.filePath ).fileName() ;
	}

	if( item.title.isEmpty() && item.url.isEmpty() ){

		return ;
	}

	if( item.timestamp <= 0 ){

		item.timestamp = QDateTime::currentSecsSinceEpoch() ;
	}

	if( item.sizeBytes <= 0 && !item.filePath.isEmpty() ){

		const QFileInfo fi( item.filePath ) ;

		if( fi.exists() ){

			item.sizeBytes = fi.size() ;
		}
	}

	if( !item.url.isEmpty() || !item.filePath.isEmpty() ){

		for( int i = g_entries.size() - 1 ; i >= 0 ; --i ){

			const bool sameUrl = !item.url.isEmpty() && g_entries[ i ].url == item.url ;
			const bool sameFile = !item.filePath.isEmpty() && g_entries[ i ].filePath == item.filePath ;

			if( ( sameUrl && sameFile ) || ( sameFile && item.url.isEmpty() ) ){

				g_entries.removeAt( i ) ;
			}
		}
	}

	g_entries.prepend( item ) ;

	while( g_entries.size() > MaxHistoryEntries ){

		g_entries.removeLast() ;
	}

	saveHistory() ;
	notifyHistoryChanged() ;
}

QList< HistoryEntry > recentDownloads( int limit )
{
	ensureLoaded() ;

	if( limit <= 0 || g_entries.size() <= limit ){

		return g_entries ;
	}

	return g_entries.mid( 0,limit ) ;
}

void onHistoryChanged( QObject * owner,std::function< void() > callback )
{
	if( !owner || !callback ){

		return ;
	}

	g_historyListeners.append( { owner,std::move( callback ) } ) ;
}

void recordDownload( const QString& title,const QString& url,const QString& filePath,
		     const QString& engine,qint64 sizeBytes )
{
	HistoryEntry entry ;
	entry.title = title ;
	entry.url = url ;
	entry.filePath = filePath ;
	entry.engine = engine ;
	entry.timestamp = QDateTime::currentSecsSinceEpoch() ;
	entry.sizeBytes = sizeBytes ;

	recordDownload( entry ) ;
}

void openHistoryDrawer( QWidget * host )
{
	if( !host || !host->isVisible() ){

		return ;
	}

	QWidget * overlayHost = host->window() ? host->window() : host ;
	auto& sheets = historySheets() ;
	HistorySheet * sheet = sheets.value( overlayHost,nullptr ) ;

	if( !sheet ){

		sheet = new HistorySheet( overlayHost ) ;
		sheets.insert( overlayHost,sheet ) ;
		QObject::connect( overlayHost,&QObject::destroyed,[ overlayHost ](){

			historySheets().remove( overlayHost ) ;
		} ) ;
	}

	sheet->toggleOrShow() ;
}

bool isHistoryDrawerOpen( QWidget * host )
{
	if( !host ){

		return false ;
	}

	QWidget * overlayHost = host->window() ? host->window() : host ;
	auto * sheet = historySheets().value( overlayHost,nullptr ) ;
	return sheet && sheet->isOpen() ;
}
}
